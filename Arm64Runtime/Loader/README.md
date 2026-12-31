# ARM64 PE image loader

`Arm64PeImage` inspects and maps a bounded subset of ARM64 PE32+ EFI
applications into caller-owned guest memory. It checks section ranges,
overlap, executable entry alignment and relocation bounds. It supports
DIR64 relocations and rejects imports, TLS and CLR. The image limit is
64 MiB. On error the caller must discard the destination.

The caller supplies the guest virtual base and must enforce its own image
authorization and signature policy. The loader does not establish page
permissions, supply EFI services or execute code.

Run the host tests from the OpenCorePkg root.

```sh
python3 Arm64Runtime/Loader/Tests/TestPeImage.py
```

The TCG EFI probe additionally builds `ProbeEntry.S` as an ARM64 EFI
image, maps it and executes its entry instructions using a test ABI.
See `../Tcg/Qemu/Port/README.md` for the OVMF test.


## EFI runner

`Arm64EfiRunnerLib` loads a caller-authorized ARM64 PE image into
caller-owned guest RAM, starts its entry point through TCG and dispatches
the implemented console and boot services. It returns the guest EFI status
on entry return and reports unsupported exits or a step limit to the caller.
The caller must enforce image authorization and supply the runtime library
and sufficient RAM. This runner does not implement a macOS machine or install
the OpenCore boot protocol.

The QEMU runtime EFI test runs a synthetic PE application and checks its
return value. The test does not establish macOS boot compatibility.
