#!/usr/bin/env python3
"""Exercise the bounded ARM64 PE loader with synthetic files. GPL-2.0-or-later."""
import ctypes as c
from pathlib import Path
import platform
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
P = struct.pack_into


def fixture():
    b = bytearray(0x600)
    P("<H", b, 0, 0x5a4d)
    P("<I", b, 60, 0x80)
    P("<IHH", b, 0x80, 0x4550, 0xaa64, 2)
    P("<H", b, 0x80 + 20, 240)
    o = 0x98
    P("<H", b, o, 0x20b)
    P("<I", b, o + 16, 0x1000)
    P("<Q", b, o + 24, 0x100000)
    P("<II", b, o + 56, 0x3000, 0x200)
    P("<H", b, o + 68, 10)
    P("<I", b, o + 108, 16)
    P("<II", b, o + 112 + 5 * 8, 0x2000, 12)
    t = o + 240
    P("<IIII", b, t + 8, 0x100, 0x1000, 0x200, 0x200)
    P("<I", b, t + 36, 0x60000020)
    P("<IIII", b, t + 40 + 8, 0x100, 0x2000, 0x200, 0x400)
    P("<Q", b, 0x208, 0x100123)
    P("<IIHH", b, 0x400, 0x1000, 12, 0xa008, 0)
    return b


class Image(c.Structure):
    _fields_ = [("base", c.c_uint64)] + [(n, c.c_uint32) for n in
                ("size", "headers", "entry", "sections", "count", "reloc", "reloc_size")]


def main():
    with tempfile.TemporaryDirectory() as tmp:
        libpath = Path(tmp) / ("loader.dylib" if platform.system() == "Darwin" else "loader.so")
        subprocess.run(["cc", "-Wall", "-Wextra", "-Werror", "-fPIC",
                        "-dynamiclib" if platform.system() == "Darwin" else "-shared",
                        str(ROOT / "Arm64PeImage.c"), "-o", str(libpath)], check=True)
        lib = c.CDLL(str(libpath))
        lib.OcPeInspect.argtypes = [c.c_void_p, c.c_size_t, c.POINTER(Image)]
        lib.OcPeLoad.argtypes = [c.c_void_p, c.c_size_t, c.c_void_p, c.c_size_t,
                                 c.c_uint64, c.POINTER(Image)]
        img = Image()
        def inspect(b, size=None):
            buf = (c.c_ubyte * len(b)).from_buffer(b)
            return lib.OcPeInspect(buf, len(b) if size is None else size, c.byref(img))
        def load(b, base=0x200000, capacity=0x3000):
            src = (c.c_ubyte * len(b)).from_buffer(b)
            dst = (c.c_ubyte * 0x3000)()
            result = lib.OcPeLoad(src, len(b), dst, capacity, base, c.byref(img))
            return result, bytes(dst)
        b = fixture()
        assert inspect(b) == 0 and img.entry == 0x1000
        result, dst = load(b)
        assert result == 0 and struct.unpack_from("<Q", dst, 0x1008)[0] == 0x200123
        assert dst[0x1800:0x1900] == bytes(0x100)
        assert load(b, capacity=1)[0] == 3
        assert inspect(b, 63) == 1
        for offset, fmt, value, expected in [
            (0x84, "<H", 0x8664, 2),  # wrong machine
            (0x98 + 16, "<I", 0x1001, 1),  # misaligned entry
            (0x98 + 240 + 40 + 12, "<I", 0x1000, 1),  # overlapping sections
            (0x98 + 240 + 20, "<I", 0xfffffff0, 1),  # raw outside file
            (0x98 + 112 + 8, "<I", 0x1000, 2),  # imports
        ]:
            bad = fixture()
            P(fmt, bad, offset, value)
            assert inspect(bad) == expected, hex(offset)
        bad = fixture()
        P("<H", bad, 0x408, 0x3008)
        assert load(bad)[0] == 2  # unsupported relocation
        bad = fixture()
        P("<H", bad, 0x408, 0xa008)
        P("<I", bad, 0x400, 0x2000)
        assert load(bad)[0] == 1  # relocation modifies its own directory
        bad = fixture()
        P("<II", bad, 0x98 + 112 + 5 * 8, 0, 0)
        assert load(bad)[0] == 2  # no relocations at a different base
        assert load(bad, base=0x100000)[0] == 0
        src = (c.c_ubyte * len(b)).from_buffer(b)
        assert lib.OcPeLoad(src, len(b), src, len(b), 0x100000, c.byref(img)) != 0
    print("PASS ARM64 PE loader bounds and relocation tests")


if __name__ == "__main__":
    main()
