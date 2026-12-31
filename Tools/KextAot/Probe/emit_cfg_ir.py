#!/usr/bin/env python3
"""Emit the LLVM dispatcher/state skeleton for an extracted CFG."""
import argparse
import json
from pathlib import Path


def emit(source):
    data = json.loads(source.read_text())
    blocks = data['blocks']
    lines = [
        '; Generated CFG state skeleton',
        f'; source: {data["file"]}',
        '%GuestState = type { [16 x i64], i64, i64, i64, ptr }',
        '',
        'declare void @__aot_unlifted_block(ptr, i64)',
        '',
    ]
    for block in blocks:
        address = int(block['address'], 16)
        lines += [
            f'define internal i64 @aot_block_{address:x}(ptr %state) {{',
            'entry:',
            f'  call void @__aot_unlifted_block(ptr %state, i64 {address})',
            f'  ret i64 {address}',
            '}', '',
        ]
    lines += ['define i64 @aot_dispatch(ptr %state, i64 %pc) {', 'entry:',
              '  switch i64 %pc, label %unsupported [']
    for block in blocks:
        address = int(block['address'], 16)
        lines.append(f'    i64 {address}, label %block_{address:x}')
    lines += [
        '  ]',
        'unsupported:',
        '  call void @__aot_unlifted_block(ptr %state, i64 %pc)',
        '  ret i64 -1',
    ]
    for block in blocks:
        address = int(block['address'], 16)
        lines += [f'block_{address:x}:',
                  f'  %next_{address:x} = call i64 @aot_block_{address:x}(ptr %state)',
                  f'  ret i64 %next_{address:x}']
    lines.append('}')
    return '\n'.join(lines) + '\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    args.output.write_text(emit(args.source))
