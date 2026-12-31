# OpenCore provider build

The experimental X64 provider is linked into OpenCore when
`ARM64_QEMU_TCG_ENABLE=TRUE` is set. The default build links a no-op provider.
No extra picker entry or UEFI driver configuration is required. The existing
`UEFI/Arm64Runtime/Mode` controls routing. The build flag is independent of
that runtime setting.

After initializing the EDK II workspace with OpenCorePkg and its dependencies,
build the two variants with the CLANGPDB toolchain:

```sh
python3 OpenCorePkg/Arm64Runtime/Tools/build-opencore-variants.py \
  --output /tmp/opencore-arm64-build
```

The script saves both EFI files, logs, sizes, hashes and build durations.
Build times depend on cache state and are not guest CPU benchmarks. The
QEMU-enabled build currently targets X64 with CLANGPDB and requires executable
page allocation and firmware memory permission support at runtime.

## Scope

The provider installs the existing ARM64 boot protocol and runs an ARM64 EFI
application in a bounded guest environment. It authenticates the exact image
bytes through the platform Security2 policy and fails closed if unavailable.
The EFI application runner is not an Apple VM machine. It does not yet load
AVPBooter, Apple auxiliary images, a macOS kernel or a Recovery environment.
Its fixed RAM and instruction limits are prototype limits. Existing OpenCore
x86 boot remains available when the mode is Disabled.

A successful build does not demonstrate a successful picker handoff or macOS
boot. Validate the real Apple firmware and device chain in an isolated VM
before enabling this experimental build on a production machine. No legacy
x86 kernel extension support is implied.
