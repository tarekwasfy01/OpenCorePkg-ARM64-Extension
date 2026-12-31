# ARM64 runtime implementation status

Updated: 2026-12-30

This document separates working code and measured results from proposed work.
It is a checkpoint for the ARM64 OpenCore extension, not a macOS boot claim.

## OpenCore build checkpoint

The X64 OpenCore application now links the optional ARM64 EFI boot provider
when built with `ARM64_QEMU_TCG_ENABLE=TRUE`. Both standard and TCG DEBUG
CLANGPDB builds passed. See [provider build](OpenCore-Provider.md) and
[build measurements](../Benchmarks/opencore-build/README.md). The provider
runs bounded EFI applications; it does not yet implement the Apple VM boot
chain or demonstrate macOS Recovery. The work-front table below contains
historical checkpoints and is not evidence of a complete machine.

## Latest runtime checkpoint

The runtime now exercises stage-1 translation, EL1 exception delivery, a
virtual timer, a partial single-CPU GICv3, MMIO dispatch and the VMApple
doorbell and HVC filter. OVMF tests execute guest instructions through both
the scalar adapter and the EDK-built QEMU TCG probe path. The EFI console
test follows guest system-table and protocol pointers through an HVC
trampoline and returns to the guest. Host tests cover device and console
bounds. See `Platform/Gic`, `Platform/Vmapple` and `Efi` for scope.

The linked steelbrain experiment reports macOS 27 boots using Linux,
Ambrosia, Reims and its pinned QEMU fork. Its installed VM and auxiliary
storage are prerequisites. Its results are external measurements. Our
runtime still lacks the complete Apple firmware, boot services, platform
devices, storage and a validated macOS boot path. The console is a test
adapter and has no production picker handoff. No Recovery or desktop
success or integrated macOS performance ratio has been measured.

Run the two EFI regression modes with `Tcg/Tests/run-efi.sh`, setting
`OC_QEMU_TCG_LIBRARY` and `OC_QEMU_RUNTIME_LIBRARY` to the EDK-built
libraries for the QEMU TCG mode. Without these variables the script uses
the scalar adapter. The table below describes the earlier checkpoint and
retains its historical context.

## Work-front overview

| Work front | Present evidence | Missing work / blocker | Next useful gate |
| --- | --- | --- | --- |
| OpenCore picker and config | x86-64 OpenCore can detect an ARM64 EFI entry and route it to a provider. `UEFI -> Arm64Runtime -> Mode` supports `Disabled`, `Auto`, and `Forced`, with a disabled default and firmware policy checks. | The limited EFI execution prototype is not a picker provider or an ARM64 system machine. | Connect the picker only when a complete guest boot provider exists. |
| QEMU TCG/JIT in EFI | An EFI prototype decodes selected instructions with QEMU’s A64 decoder and emits x64 code using QEMU scalar emitter primitives. OVMF checks registers, NZCV, branches and bounded RAM accesses. | The local lowering bypasses QEMU TCG IR and its allocator. The full translator, system CPU, MMU and firmware handoff remain absent. | Port the QEMU TCG pipeline and system dependencies; validate exception and interrupt behavior. |
| JIT code pages | `Tcg/X64JitCodePages.c` allocates EFI pages and switches W^X permissions. The prototype regenerates code on each call. | The block index is not connected to a persistent code cache. Boot services are required. | Integrate QEMU block lifetime, invalidation and post-boot memory ownership. |
| Guest RAM and executable pages | The EFI prototype resolves flat RAM spans and executes selected load/store instructions. OVMF checks widths, signed loads and range errors. | No guest MMU, memory attributes, MMIO or architectural fault delivery. | Port QEMU system memory and exception handling. |
| HVC bridge ABI | `Bridge/` has a versioned request/response ABI, guest-offset range checks, service registration and serialized dispatch. Host tests report 15 validator and 18 dispatcher checks passing. | There is no architectural HVC exception hook from an ARM64 CPU. The EFI test fabricates an ESR-shaped value and calls the helper. No block/network/USB/audio/input/display adapter is registered in production. | First integrate the dispatcher with a real TCG exit path; then add one device adapter with a narrowly specified guest contract. |
| Bridge build integration | `Arm64HostBridgeLib.inf` is registered in the DSC and compiles in the OpenCore X64/IA32 DEBUG, RELEASE and NOOPT builds. | No OpenCore module links or calls this library yet. The local XCODE5 archive uses Apple object symbols, while the separate OVMF harness links PE/COFF; the harness therefore compiles the same source directly. | Add a consumer only when a provider owns the real call path; preserve the distinction between build coverage and runtime coverage. |
| HackintARM platform | HackintARM is a working ARM64/QEMU platform reference with Gatehouse, Trestle and guest-visible device models. Its documented macOS path uses ARM QEMU `virt` and ARM EL2 behavior. | Gatehouse/Trestle cannot be copied as-is into x86 UEFI: they depend on AArch64 EL2, architectural registers and ARM interrupt/PSCI behavior. The OpenCore fork has no equivalent machine model. | Port behavior and device contracts individually behind a new x86-hosted platform layer; do not treat IDs/SMBIOS as device emulation. |
| Apple boot firmware and Recovery | A local macOS 26.6.2 Intel BaseSystem passed chunklist/integrity checks; Apple `boot.efi` ran and loaded the kernel collection before failing to open the selected model's IM4M path. Logs do not show Recovery readiness. | That is an x86 Recovery diagnostic, not ARM64 Recovery. An Apple ARM restore image/boot firmware chain and the ARM machine model are not connected to OpenCore. | Keep signature checks enabled; first obtain a valid, authorized ARM64 restore input and prove the in-process ARM64 EFI gate before attempting macOS. |
| Graphics | HackintARM's separate Lantern/reims-vgpu path has documented end-to-end guest graphics evidence in its own ARM QEMU environment. | No compatible GPU/display device or macOS guest driver exists in this OpenCore x86-hosted runtime. Native host GPU pass-through is not implied by OpenCore property spoofing. | Treat graphics as a later device/driver milestone after CPU, memory, interrupts and storage boot. |
| Legacy x86 Kext bridge | The repository documents ABI and object-model limits and has a generic message dispatcher. | Arbitrary Intel kernel extensions cannot execute against ARM64 XNU through a simple register thunk. Kernel C++ objects, callbacks, memory, locking, DMA, security and lifecycle all differ. No Kext loader or cross-ISA kernel bridge exists. | Do not expose a plist toggle or claim support. Consider only a specific host service with a guest-native driver and explicit protocol. |
| Plist hardware options | The runtime mode setting is present. | HackintARM machine/device/security profile options and hybrid Kext switches are not implemented. | Add each setting only with a working provider capability, validation rules, safe default and tests. |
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

1. Keep the existing picker, policy, host bridge and EFI fixture checks green.
2. The first prototype design is recorded in [`TCG-Integration-Audit.md`](TCG-Integration-Audit.md): one CPU, bounded flat RAM, QEMU's ARM translator and native x86-64 JIT behind a small adapter.
3. Implement an in-process ARM64 instruction smoke test in one EFI process. It must use QEMU's ARM translator and x86-64 backend and prove register and guest-memory changes. A second QEMU process or a synthetic ESR helper call does not qualify.
4. Add exceptions and memory translation, then UEFI handoff, interrupt/timer support and one storage device. Track each as a separate acceptance gate.
5. Only after the ARM64 EFI guest gate passes, connect an authorized ARM64 Apple restore image and verify the signed boot chain. Keep Recovery and macOS results separate from synthetic fixtures.
6. Add HackintARM-compatible device contracts one at a time. Defer graphics and all legacy Kext claims until their required guest drivers and service boundaries exist.
7. Benchmark each accepted gate with unchanged input images, warm-up policy, run count, host/QEMU details, medians and dispersion. Never use picker times as translation throughput.

## Current validation commands

From the OpenCorePkg root:

```sh
Arm64Runtime/Bridge/Tests/run.sh
Arm64Runtime/Bridge/Tests/run-efi.sh
Arm64Runtime/Tcg/Tests/run-efi.sh
```

The bridge and JIT-page EFI tests build their own PE/COFF objects for the local
OVMF harness. The OpenCore XCODE5 build separately verifies the registered
bridge and JIT-page libraries. The optional captured-block test executes pretranslated QEMU ARM64 blocks. See `Tcg/HostProbe/README.md` for reproduction.
