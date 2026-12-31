"""Pack file-backed ELF load segments at their QEMU flash addresses."""
from pathlib import Path
import struct
import sys

elf = Path(sys.argv[1]).read_bytes()
if elf[:6] != b"\x7fELF\x02\x01":
    raise ValueError("Expected little-endian ELF64")
offset = struct.unpack_from("<Q", elf, 32)[0]
entry_size, count = struct.unpack_from("<HH", elf, 54)
segments = []
for i in range(count):
    kind, _, start, _, address, size, _, _ = struct.unpack_from(
        "<II6Q", elf, offset + i * entry_size)
    if kind == 1 and size:
        if address + size > 64 * 1024 * 1024 or start + size > len(elf):
            raise ValueError("File-backed segment outside ROM or ELF")
        segments.append((address, elf[start:start + size]))
image = bytearray()
for address, data in sorted(segments):
    if address < len(image):
        raise ValueError("Overlapping ROM segments")
    image.extend(bytes(address - len(image)))
    image.extend(data)
Path(sys.argv[2]).write_bytes(image)
