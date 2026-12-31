#!/usr/bin/env python3
"""Extract disassembled x86_64 basic blocks and their original bytes."""
import argparse
import json
from pathlib import Path
import re
import subprocess

LINE = re.compile(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2}\s+)+)(.*)$')
LABEL = re.compile(r'^\s*([0-9a-f]+) <(.+)>:$')


def extract(path):
    text = subprocess.check_output(
        ['xcrun', 'llvm-objdump', '-d', str(path)], text=True, errors='replace')
    instructions = []
    for line in text.splitlines():
        match = LINE.match(line)
        if match:
            raw = bytes.fromhex(match.group(2))
            instructions.append((int(match.group(1), 16), raw, match.group(3).strip()))
    if not instructions:
        raise ValueError('no instruction bytes found')
    starts = {instructions[0][0]}
    for line in text.splitlines():
        match = LABEL.match(line)
        if match:
            starts.add(int(match.group(1), 16))
    addresses = {address for address, _, _ in instructions}
    for index, (address, raw, disassembly) in enumerate(instructions):
        mnemonic = disassembly.split(None, 1)[0].lower() if disassembly else ''
        if mnemonic.startswith('j'):
            target = re.search(r'0x([0-9a-f]+)', disassembly)
            if target and int(target.group(1), 16) in addresses:
                starts.add(int(target.group(1), 16))
        if mnemonic.startswith('j') or mnemonic.startswith('ret') or mnemonic in ('ud2', 'hlt'):
            if index + 1 < len(instructions):
                starts.add(instructions[index + 1][0])
    blocks = []
    current = None
    for address, raw, disassembly in instructions:
        if address in starts:
            if current is not None:
                blocks.append(current)
            current = {'address': address, 'bytes': bytearray(), 'instructions': []}
        if current is None:
            continue
        current['bytes'].extend(raw)
        current['instructions'].append({'address': hex(address), 'size': len(raw),
                                        'text': disassembly})
    if current is not None:
        blocks.append(current)
    for block in blocks:
        block['address'] = hex(block['address'])
        block['size'] = len(block['bytes'])
        terminal = block['instructions'][-1]['text'].split(None, 1)[0].lower()
        if terminal.startswith(('j', 'ret', 'call')) or terminal in ('ud2', 'hlt'):
            terminal_size = block['instructions'][-1]['size']
            block['terminator'] = terminal
            block['terminator_size'] = terminal_size
            body_size = len(block['bytes']) - terminal_size
            block['body_bytes'] = bytes(block['bytes'][:body_size]).hex()
        else:
            block['terminator'] = None
            block['terminator_size'] = 0
            block['body_bytes'] = bytes(block['bytes']).hex()
        block['bytes'] = bytes(block['bytes']).hex()
    return {'file': str(path), 'instructions': len(instructions),
            'blocks': blocks, 'basic_blocks': len(blocks)}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('-o', '--output', type=Path)
    args = parser.parse_args()
    encoded = json.dumps(extract(args.binary), indent=2) + '\n'
    if args.output:
        args.output.write_text(encoded)
    else:
        print(encoded, end='')
