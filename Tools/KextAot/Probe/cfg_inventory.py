#!/usr/bin/env python3
"""Build a conservative direct-control-flow inventory for a Mach-O kext."""
import argparse
import collections
import json
from pathlib import Path
import re
import subprocess

INSTRUCTION = re.compile(r'^\s*([0-9a-f]+):\s+(.+?)\s*$')
TARGET = re.compile(r'(?:^|\s)(?:0x)?([0-9a-f]+)(?:\s|$)')


def inventory(path):
    output = subprocess.check_output(
        ['xcrun', 'llvm-objdump', '-d', '--no-show-raw-insn', str(path)],
        text=True, errors='replace')
    instructions = []
    functions = []
    for line in output.splitlines():
        match = INSTRUCTION.match(line)
        if match:
            address, text = int(match.group(1), 16), match.group(2)
            mnemonic = text.split(None, 1)[0].lower()
            instructions.append((address, mnemonic, text))
            continue
        if '<' in line and line.strip().endswith('>:'):
            match = re.match(r'^\s*([0-9a-f]+) <(.+)>:$', line.strip())
            if match:
                functions.append((int(match.group(1), 16), match.group(2)))
    if not instructions:
        raise ValueError('no disassembled instructions')
    addresses = {address for address, _, _ in instructions}
    blocks = {instructions[0][0]}
    direct_edges = []
    indirect_branches = 0
    calls = 0
    returns = 0
    opcode_counts = collections.Counter(mnemonic for _, mnemonic, _ in instructions)
    for index, (address, mnemonic, text) in enumerate(instructions):
        is_conditional = mnemonic.startswith('j') and mnemonic not in ('jmp',)
        is_jump = mnemonic == 'jmp' or is_conditional
        if mnemonic.startswith('call'):
            calls += 1
        if mnemonic.startswith('ret'):
            returns += 1
        if is_jump:
            tail = text[len(mnemonic):]
            target_match = TARGET.search(tail)
            if target_match:
                target = int(target_match.group(1), 16)
                if target in addresses:
                    blocks.add(target)
                    direct_edges.append([address, target, mnemonic])
            else:
                indirect_branches += 1
            if is_conditional and index + 1 < len(instructions):
                blocks.add(instructions[index + 1][0])
        elif mnemonic.startswith('ret') or mnemonic in ('ud2', 'hlt'):
            if index + 1 < len(instructions):
                blocks.add(instructions[index + 1][0])
    return {
        'file': str(path),
        'instructions': len(instructions),
        'functions': len(functions),
        'function_entries': [{'address': hex(a), 'name': n} for a, n in functions],
        'basic_blocks': len(blocks),
        'direct_edges': len(direct_edges),
        'direct_edge_samples': [[hex(a), hex(b), m] for a, b, m in direct_edges[:32]],
        'indirect_branches': indirect_branches,
        'calls': calls,
        'returns': returns,
        'opcode_counts': dict(sorted(opcode_counts.items())),
        'entry_addresses': [hex(a) for a in sorted(blocks)],
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('-o', '--output', type=Path)
    args = parser.parse_args()
    result = inventory(args.binary)
    encoded = json.dumps(result, indent=2) + '\n'
    if args.output:
        args.output.write_text(encoded)
    else:
        print(encoded, end='')
