#!/usr/bin/env python3
"""Build pinned QEMU TCG for an isolated, single-vCPU EFI probe."""
import argparse
import hashlib
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("--output", type=Path, required=True)
parser.add_argument("--clang", default="clang")
parser.add_argument("--efi", action="store_true")
parser.add_argument("--edk2", type=Path)
parser.add_argument("--zig", type=Path)
parser.add_argument("--tcg-library", type=Path, help="Use the EDK II built QEMU TCG library")
args = parser.parse_args()
port = Path(__file__).resolve().parent
upstream = port.parent / "Upstream"
tcg = port.parents[1]
loader = tcg.parent / "Loader"
if args.efi and not (args.edk2 and args.zig):
    parser.error("--efi requires --edk2 and --zig")
for line in (port / "UPSTREAM.sha256").read_text().splitlines():
    digest, name = line.split("  ", 1)
    if hashlib.sha256((upstream / name).read_bytes()).hexdigest() != digest:
        raise SystemExit(f"Upstream hash mismatch: {name}")
args.output.mkdir(parents=True, exist_ok=True)
includes = [port / "Include", upstream, upstream / "include", upstream / "tcg",
            upstream / "tcg/x86_64", upstream / "host/include/x86_64",
            upstream / "host/include/generic"]
common = ["-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-mno-red-zone",
          "-O2", "-ffunction-sections", "-fdata-sections"]
# The GNU target gives QEMU unsigned enum bitfields while retaining the
# Windows x64 calling convention used by EFI. MSVC changes enum signedness.
gnu = ["--target=x86_64-pc-windows-gnu", "-std=gnu11", "-D__thread=",
       "-Wno-initializer-overrides", *common, *[f"-I{p}" for p in includes]]
objects = []
sources = [upstream / "tcg" / f"{n}.c" for n in
           ("tcg", "tcg-common", "tcg-op", "optimize", "tcg-op-ldst",
            "tcg-op-vec", "tcg-op-gvec")]
sources += [upstream / "util/interval-tree.c"]
if args.efi:
    sources += [port / "Runtime" / f"{n}.c" for n in
                ("TcgProbe", "TcgMemory", "TcgBranch", "ProbeHost", "ProbeHelpers")]
if args.tcg_library and not args.efi:
    parser.error("--tcg-library requires --efi")
if args.tcg_library:
    sources = []
    objects.append(args.tcg_library)
for source in sources:
    obj = args.output / f"{source.stem}.obj"
    subprocess.run([args.clang, *gnu, "-c", str(source), "-o", str(obj)], check=True)
    objects.append(obj)
if args.efi:
    fixture_obj = args.output / "ProbeEntry.obj"
    fixture = args.output / "ProbeEntry.efi"
    subprocess.run([args.clang, "--target=aarch64-pc-windows-msvc", "-c",
                    str(loader / "ProbeEntry.S"), "-o", str(fixture_obj)], check=True)
    subprocess.run([str(args.zig), "lld-link", "/machine:arm64",
                    "/subsystem:efi_application", "/entry:ProbeEntry", "/nodefaultlib",
                    "/base:0x100000", f"/out:{fixture}", str(fixture_obj)], check=True)
    (args.output / "ProbeEntryFixture.h").write_text(
        "static const unsigned char mArm64Fixture[] = {" +
        ",".join(str(b) for b in fixture.read_bytes()) + "};\n")
    msvc = ["--target=x86_64-pc-windows-msvc", "-fshort-wchar", *common,
            f"-I{args.edk2}", f"-I{args.edk2 / 'X64'}", f"-I{args.output}"]
    for source in (loader / "Arm64PeImage.c", port / "Tests/ProbeEfi.c", port / "Runtime/ProbeDecode.c",
                   tcg / "Qemu/Decode/A64Decode.c", tcg / "X64JitCodePages.c"):
        obj = args.output / f"{source.stem}.obj"
        subprocess.run([args.clang, *msvc, "-c", str(source), "-o", str(obj)], check=True)
        objects.append(obj)
    subprocess.run([str(args.zig), "lld-link", "/subsystem:efi_application",
                    "/entry:EfiMain", "/nodefaultlib", "/machine:x64",
                    "/dynamicbase", "/opt:ref", f"/out:{args.output / 'BOOTX64.EFI'}",
                    *map(str, objects)], check=True)
    print("Built isolated QEMU A64 TCG EFI probe")
else:
    print("Compiled QEMU TCG COFF objects (compile probe only)")
