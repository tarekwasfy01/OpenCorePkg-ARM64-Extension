#!/usr/bin/env python3
"""Run the Rellume leaf adapter over extracted blocks and record outcomes."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile


def run(adapter, source, output, limit):
    blocks = json.loads(source.read_text())['blocks']
    if limit:
        blocks = blocks[:limit]
    result = {'source': str(source), 'blocks': len(blocks), 'lifted': 0,
              'rejected': 0, 'errors': []}
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for index, block in enumerate(blocks):
            binary = root / 'block.bin'
            ir = root / f'block-{index}.ll'
            binary.write_bytes(bytes.fromhex(block.get('body_bytes', block['bytes'])))
            address = block['address']
            process = subprocess.run(
                [str(adapter), address, str(binary), str(ir), f'block_{index}'],
                text=True, capture_output=True)
            if process.returncode == 0 and ir.exists():
                result['lifted'] += 1
            else:
                result['rejected'] += 1
                if len(result['errors']) < 32:
                    result['errors'].append({
                        'index': index, 'address': address,
                        'size': block['size'],
                        'terminator': block.get('terminator'),
                        'message': (process.stdout + process.stderr).strip()[-400:],
                    })
    output.write_text(json.dumps(result, indent=2) + '\n')
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--adapter', type=Path, required=True)
    parser.add_argument('--limit', type=int, default=0)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    result = run(args.adapter, args.source, args.output, args.limit)
    print(result)
