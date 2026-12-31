#!/usr/bin/env python3
"""Create a synthetic GPT with empty Apple container partitions for BDIF tests."""
import argparse
import struct
import uuid
import zlib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output")
args = parser.parse_args()
sector = 512
disk = bytearray(256 * sector)
entries = memoryview(disk)[2 * sector:34 * sector]
for index, (kind, first, last) in enumerate((
    ("7c3457ef-0000-11aa-aa11-00306543ecac", 40, 119),
    ("69646961-6700-11aa-aa11-00306543ecac", 120, 199),
)):
    start = index * 128
    entries[start:start+16] = uuid.UUID(kind).bytes_le
    entries[start+16:start+32] = uuid.UUID(int=index+1).bytes_le
    struct.pack_into("<QQ", entries, start+32, first, last)
header = memoryview(disk)[sector:2*sector]
header[:8] = b"EFI PART"
struct.pack_into("<II", header, 8, 0x10000, 92)
struct.pack_into("<QQQQ", header, 24, 1, 255, 34, 222)
header[56:72] = uuid.UUID(int=3).bytes_le
struct.pack_into("<QIII", header, 72, 2, 128, 128, zlib.crc32(entries))
struct.pack_into("<I", header, 16, zlib.crc32(header[:92]))
with open(args.output, "wb") as output:
    output.write(disk)
