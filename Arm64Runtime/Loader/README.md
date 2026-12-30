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
