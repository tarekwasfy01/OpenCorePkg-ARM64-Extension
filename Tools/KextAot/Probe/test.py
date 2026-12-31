#!/usr/bin/env python3
"""Boot the same ROM with independent x86 Mach-O inputs."""
import argparse
import os
from pathlib import Path
import re
import selectors
import struct
import subprocess
import time


def boot(qemu, rom, source):
    cmd = [qemu, "-machine", "virt,secure=off,virtualization=off", "-accel", "tcg",
           "-cpu", "max", "-m", "128M", "-nodefaults", "-display", "none",
           "-serial", "stdio", "-monitor", "none", "-bios", str(rom.resolve()),
           "-device", f"loader,file={source.resolve()},addr=0x41000000,force-raw=on"]
    lines = bytearray()
    until = time.monotonic() + 15
    with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as vm:
        try:
            with selectors.DefaultSelector() as selector:
                selector.register(vm.stdout, selectors.EVENT_READ)
                while time.monotonic() < until and selector.select(max(0, until - time.monotonic())):
                    part = os.read(vm.stdout.fileno(), 4096)
                    if not part:
                        break
                    lines.extend(part)
                    if re.search(rb"BOOT-TRANSLATE (PASS|REJECTED).*\r\n", lines):
                        break
        finally:
            if vm.poll() is None:
                vm.terminate()
            try:
                vm.wait(timeout=3)
            except subprocess.TimeoutExpired:
                vm.kill()
                vm.wait()
    return bytes(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--qemu", default="qemu-system-aarch64")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    cases = [("mask1", 1, 0xc3, None, False), ("mask2", 0x87654321, 0xc3, None, False),
             ("zero", 0, None, "__zero__", False),
             ("constant", 0x12345678, None, "__const__", False),
             ("bad-ret", 3, 0xcc, None, True), ("memcmp", 3, None, "_memcmp", False),
             ("other-import", 3, None, "_unbound", True),
             ("bad-relocation", 3, None, "_memcmp", True),
             ("linked-mask3", 3, None, "_memcmp", False),
             ("linked-mask5", 5, None, "_memcmp", False),
             ("linked-unknown", 3, None, "_unbound", True),
             ("linked-bad-relocation", 3, None, "_memcmp", True)]
    for name, mask, tail, symbol, reject in cases:
        linked = name.startswith("linked-")
        assembly = args.out / (name + ".s")
        if symbol == "__zero__":
            assembly.write_text(".text\n.byte 0x31, 0xc0, 0xc3\n")
        elif symbol == "__const__":
            assembly.write_text(".text\n.byte 0xb8\n.long 0x12345678\n.byte 0xc3\n")
        elif symbol:
            assembly.write_text(f".text\n.globl _probe\n_probe:\n"
                                f".byte 0x81, 0xe2\n.long {mask}\njmp {symbol}\n")
        else:
            assembly.write_text(f".text\n.byte 0x89, 0xf8, 0x25\n.long {mask}\n.byte {tail}\n")
        obj = assembly.with_suffix(".o")
        subprocess.run(["clang", "-target", "x86_64-apple-macos", "-c", str(assembly),
                        "-o", str(obj)], check=True)
        if linked:
            binary = assembly.with_suffix(".x86.kextbin")
            subprocess.run(["clang", "-target", "x86_64-apple-macos26.0", "-mkernel",
                            "-nostdlib", "-Wl,-kext,-undefined,dynamic_lookup", str(obj),
                            "-o", str(binary)], check=True)
            data = bytearray(binary.read_bytes())
            assert struct.unpack_from("<I", data, 12)[0] == 11
        else:
            data = bytearray(obj.read_bytes())
        if name.endswith("bad-relocation"):
            if linked:
                cursor = 32
                for _ in range(struct.unpack_from("<I", data, 16)[0]):
                    command, size = struct.unpack_from("<II", data, cursor)
                    if command == 11:
                        reloc = struct.unpack_from("<I", data, cursor + 64)[0]
                        break
                    cursor += size
                else:
                    raise AssertionError("Expected LC_DYSYMTAB")
            else:
                assert struct.unpack_from("<I", data, 32)[0] == 0x19
                reloc = struct.unpack_from("<I", data, 32 + 72 + 56)[0]
            assert data[reloc + 7] == 0x2d
            data[reloc + 7] = 0x1d
        source = assembly.with_suffix(".input")
        source.write_bytes(struct.pack("<I", len(data)) + data)
        log = boot(args.qemu, args.rom, source)
        assembly.with_suffix(".log").write_bytes(log)
        match = re.search(rb"^MACHO ([0-9a-f]+)\r?$", log, re.MULTILINE)
        if reject:
            assert b"BOOT-TRANSLATE REJECTED\r\n" in log and match is None, log
            print(f"{name}: rejected")
            continue
        assert b"BOOT-TRANSLATE PASS (6 comparisons)\r\n" in log and match, log
        output = bytes.fromhex(match[1].decode())
        subtype = 0xc0000002 if symbol and symbol not in ("__zero__", "__const__") else 2
        filetype = 11 if linked else 1
        assert struct.unpack_from("<4I", output) == (0xfeedfacf, 0x0100000c, subtype, filetype)
        if linked:
            code = struct.unpack_from("<4I", output, 0x4000)
            assert code[:3] == (0x52800009 | mask << 5, 0x72a00009, 0x0a090042)
            assert code[3] >> 26 == 5
            assert b"_memcmp\x00" in output
            (args.out / (name + ".arm64e.kextbin")).write_bytes(output)
            print(f"{name}: linked x86 input translated at boot into ARM64e KEXTBUNDLE")
            continue
        if symbol:
            if symbol == "__zero__":
                assert len(output) == 200
                assert struct.unpack_from("<4I", output, 184) == (
                    0x2a1f03e0, 0xd65f03c0, 0xd503201f, 0xd503201f)
                (args.out / (name + ".arm64e.o")).write_bytes(output)
                print(f"{name}: translated at boot and executed")
                continue
            if symbol == "__const__":
                assert len(output) == 200
                assert struct.unpack_from("<4I", output, 184) == (
                    0x528acf00, 0x72a24680, 0xd65f03c0, 0xd503201f)
                (args.out / (name + ".arm64e.o")).write_bytes(output)
                print(f"{name}: translated at boot and executed")
                continue
            assert len(output) == 304
            assert struct.unpack_from("<4I", output, 232) == (
                0x52800069, 0x72a00009, 0x0a090042, 0x14000000)
            assert struct.unpack_from("<2I", output, 248) == (12, 0x2d000001)
            assert output[288:] == b"\0_probe\0_memcmp\0"
        else:
            assert len(output) == 200
            assert struct.unpack_from("<4I", output, 184) == (
                0x52800009 | ((mask & 0xffff) << 5), 0x72a00009 | ((mask >> 16) << 5),
                0x0a090000, 0xd65f03c0)
        (args.out / (name + ".arm64e.o")).write_bytes(output)
        print(f"{name}: translated at boot and executed")


if __name__ == "__main__":
    main()
