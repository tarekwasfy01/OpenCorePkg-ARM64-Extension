# ARM64 runtime implementation status

Updated: 2026-12-31

This document separates working code and measured results from proposed work.
It is a checkpoint for the ARM64 OpenCore extension, not a macOS boot claim.

## OpenCore and VMApple checkpoint

The standard X64 OpenCore build and the optional QEMU TCG build both pass
with CLANGPDB. The picker now has an opt-in VMApple path. With
`UEFI/Arm64Runtime/Vmapple = true`, selection of an Apple OS or Recovery
entry is sent to the provider only when its boot image is an ARM64 EFI PE.
`Mode` must also be enabled. Firmware and auxiliary storage paths, memory,
instruction budget and VMApple identity fields are plumbed through the plist
schema and validated by `ocvalidate`.

The provider authenticates and loads the configured firmware, opens the
selected whole disk read-only, opens the auxiliary image, allocates bounded
guest memory, builds the VMApple config block and starts the firmware in the
in-process TCG runtime. The reusable platform layer maps the config page,
single CPU, 24 MHz timer, GICv3, PL011, avp-rtc, BDIF reads and DMA doorbell.
The Ambrosia EFI smoke test ran 131072 guest instructions and made two
successful synthetic GPT reads. That establishes the bounded firmware prefix
and the read path. It did not reach macOS boot objects.

The guest runtime still has an incomplete AArch64 implementation and lacks
PCIe, virtio, AES, writable auxiliary storage, multi-CPU operation and
graphics. There is no authorized ARM64 macOS installation or Recovery image
connected in this workspace. No macOS 27 Recovery or desktop boot has been
verified. Benchmark results are limited to the EFI smoke instruction count,
runtime counters and build sizes. They are not integrated macOS performance.

See [VMApple runner details](../Platform/Vmapple/README.md),
[provider build](OpenCore-Provider.md), and
[EFI smoke output](../Benchmarks/vmapple-runner/README.md).

## Work-front overview

| Work front | Present evidence | Missing work / blocker | Next useful gate |
| --- | --- | --- | --- |
| OpenCore picker and config | The OpenCore application links the provider in TCG builds. Opt-in VMApple selection routes an Apple OS or Recovery entry only after its booter is identified as ARM64 EFI. Plist fields are validated by `ocvalidate`. | End-to-end picker selection has not been exercised. Disk/firmware authentication and path matching need an OVMF integration test. | Add a synthetic picker boot test with configured Ambrosia and a read-only disk, then exercise the Apple restore input. |
| QEMU TCG/JIT in EFI | The runtime uses pinned QEMU TCG sources in the X64 EFI process. OVMF tests check register/RAM changes and the Ambrosia prefix. | The port has limited instruction coverage and is not the complete QEMU translator/system CPU. | Extend instruction, fault and long-running firmware coverage against the pinned QEMU reference. |
| JIT code pages | `Tcg/X64JitCodePages.c` allocates EFI pages and switches W^X permissions. The prototype regenerates code on each call. | The block index is not connected to a persistent code cache. Boot services are required. | Integrate QEMU block lifetime, invalidation and post-boot memory ownership. |
| Guest RAM and executable pages | The EFI prototype resolves flat RAM spans and executes selected load/store instructions. OVMF checks widths, signed loads and range errors. | No guest MMU, memory attributes, MMIO or architectural fault delivery. | Port QEMU system memory and exception handling. |
| HVC bridge ABI | `Bridge/` has a versioned request/response ABI, guest-offset range checks, service registration and serialized dispatch. Host tests report 15 validator and 18 dispatcher checks passing. | There is no architectural HVC exception hook from an ARM64 CPU. The EFI test fabricates an ESR-shaped value and calls the helper. No block/network/USB/audio/input/display adapter is registered in production. | First integrate the dispatcher with a real TCG exit path; then add one device adapter with a narrowly specified guest contract. |
| Bridge build integration | `Arm64HostBridgeLib.inf` is registered in the DSC and compiles in the OpenCore X64/IA32 DEBUG, RELEASE and NOOPT builds. | No OpenCore module links or calls this library yet. The local XCODE5 archive uses Apple object symbols, while the separate OVMF harness links PE/COFF; the harness therefore compiles the same source directly. | Add a consumer only when a provider owns the real call path; preserve the distinction between build coverage and runtime coverage. |
| HackintARM platform | HackintARM is a working ARM64/QEMU platform reference with Gatehouse, Trestle and guest-visible device models. Its documented macOS path uses ARM QEMU `virt` and ARM EL2 behavior. | Gatehouse/Trestle cannot be copied as-is into x86 UEFI: they depend on AArch64 EL2, architectural registers and ARM interrupt/PSCI behavior. The OpenCore fork has no equivalent machine model. | Port behavior and device contracts individually behind a new x86-hosted platform layer; do not treat IDs/SMBIOS as device emulation. |
| Apple boot firmware and Recovery | The provider accepts configured firmware through Security2, and the standalone runner reaches Ambrosia with a synthetic disk. | No authorized ARM64 restore media is present. The firmware prefix stops before a validated macOS boot handoff. | Exercise the configured provider through the picker with an authorized ARM64 restore image and verify each handoff stage. |
| Graphics | HackintARM's separate Lantern/reims-vgpu path has documented end-to-end guest graphics evidence in its own ARM QEMU environment. | No compatible GPU/display device or macOS guest driver exists in this OpenCore x86-hosted runtime. Native host GPU pass-through is not implied by OpenCore property spoofing. | Treat graphics as a later device/driver milestone after CPU, memory, interrupts and storage boot. |
| Legacy x86 Kext bridge | The repository documents ABI and object-model limits and has a generic message dispatcher. | Arbitrary Intel kernel extensions cannot execute against ARM64 XNU through a simple register thunk. Kernel C++ objects, callbacks, memory, locking, DMA, security and lifecycle all differ. No Kext loader or cross-ISA kernel bridge exists. | Do not expose a plist toggle or claim support. Consider only a specific host service with a guest-native driver and explicit protocol. |
| Plist hardware options | VMApple mode, firmware/aux paths, RAM, instruction limit and identity fields are parsed and checked. | Device options only exist for implemented VMApple devices. There is no generic spoof or kext bridge. | Add a setting only when a device or boot capability exists and is covered by tests. |
| Benchmarks | Existing raw CSV/JSON cover OpenCore picker smoke runs and standalone QEMU CPU/ISA workloads. A 30-run picker sample is documented. | These do not measure an integrated ARM64 runtime, macOS, Kexts, or an Intel native macOS baseline. | Keep labels and raw data; begin runtime throughput/latency measurements only after the in-process acceptance gate passes. |
| Contribution and merge | Branch `tarekwasfy01-arm64-runtime-20261230` is on the user's `fork` remote. Contribution notes cover small commits, XCODE5, tests, and PR review. | No upstream maintainer review or macOS 27 boot result exists. Some fixture-dependent checks are not self-contained for a clean clone. | Maintain focused commits, record exact commands/results, and open a PR only after design feedback and a complete diff review. |

The external-project comparison and the gate for future hardware/profile plist
options are in [`External-Projects.md`](External-Projects.md). No new device
settings were added because the provider currently has no emulated hardware
capabilities to configure.

The concrete QEMU 11.2 dependency audit and the selected narrow adapter scope
are in [`TCG-Integration-Audit.md`](TCG-Integration-Audit.md). Native x86-64
JIT is selected; implementation of the ARM translator and its QEMU runtime
closure remains open.

The full gated sequence from the current JIT page primitive through ARM64 EFI,
platform devices, Apple boot, plist capabilities, compatibility bridges and
benchmarks is in [`Implementation-Roadmap.md`](Implementation-Roadmap.md).

## Immediate sequence

1. Build both OpenCore variants and validate the sample and enabled VMApple plist.
2. Run an OVMF OpenCore picker test with synthetic ARM64 EFI firmware, a synthetic GPT disk, and an auxiliary image. Verify provider invocation, Security2 behavior, root-device matching and bounded stop output.
3. Extend TCG coverage until the firmware can parse and load its boot objects without synthetic limitations.
4. Add the missing VMApple disk, AES, PCIe and virtio behavior needed for macOS boot. Keep each device tied to a pinned upstream contract and regression tests.
5. Obtain an authorized ARM64 macOS restore input and verify the boot chain through Recovery, recording Recovery and desktop success independently.
6. Benchmark comparable guest work only after integrated boot. Keep synthetic EFI execution, standalone QEMU, native x86 workloads and macOS results clearly labeled.

## Current validation commands

From the OpenCorePkg root:

```sh
Arm64Runtime/Bridge/Tests/run.sh
Arm64Runtime/Bridge/Tests/run-efi.sh
Arm64Runtime/Tcg/Tests/run-efi.sh
```

The bridge and TCG EFI tests build PE/COFF fixtures for OVMF. Set
`OC_QEMU_TCG_LIBRARY` and `OC_QEMU_RUNTIME_LIBRARY` to run the pinned QEMU
TCG path. The current Ambrosia smoke uses a synthetic GPT and is not a macOS
boot test. The CLANGPDB OpenCore build verifies the integrated application
and provider libraries. The XCODE5 contribution build remains a separate
merge requirement.

## Validation notes for 2026-12-31

The QEMU TCG library compiled with XCODE5, and the OpenCore application module
linked with `ARM64_QEMU_TCG_ENABLE=TRUE` under XCODE5 after the runtime added
its scalar emitter source and relied on EDK II `IntrinsicLib` for memory
primitives. `ocvalidate` accepted both sample plists and a temporary enabled
VMApple configuration; `plutil -lint` accepted both checked-in sample plists.

The standalone OVMF run was not completed in this pass. Its first attempt
linked an XCODE5 Mach-O archive into a PE/COFF test image, which is an invalid
artifact pairing. A follow-up CLANGPDB library build stopped when the host
volume ran out of space. The saved 131072-instruction Ambrosia result remains
an earlier CLANGPDB smoke checkpoint, not evidence for the current picker path.
The 385 MB generated EDK `Build` tree was removed after the build checks; the
current OpenCore source tree and benchmark records were kept.
