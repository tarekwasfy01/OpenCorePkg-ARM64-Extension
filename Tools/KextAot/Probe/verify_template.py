"""Check the upstream linker's output before embedding its test layout."""
from pathlib import Path
import struct
import sys

data = Path(sys.argv[1]).read_bytes()
assert len(data) <= 65536
assert struct.unpack_from("<4I", data) == (0xfeedfacf, 0x0100000c, 0xc0000002, 11)
cursor = 32
found = False
for _ in range(struct.unpack_from("<I", data, 16)[0]):
    command, size = struct.unpack_from("<2I", data, cursor)
    if command == 0x19 and data[cursor + 8:cursor + 24].rstrip(b"\0") == b"__TEXT_EXEC":
        section = cursor + 72
        assert data[section:section + 16].rstrip(b"\0") == b"__text"
        assert struct.unpack_from("<QQI", data, section + 32) == (0x4000, 16, 0x4000)
        code = struct.unpack_from("<4I", data, 0x4000)
        assert code[:3] == (0xd503201f,) * 3 and code[3] >> 26 == 5
        found = True
    cursor += size
assert found
