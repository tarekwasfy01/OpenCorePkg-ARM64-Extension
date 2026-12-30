# OpenCore ARM64 runtime extension

This directory is the isolated development area for the x86-64 OpenCore to
ARM64 runtime work. The current upstream-facing prototype adds a protocol
header and a picker handoff hook. Configuration plumbing, runtime execution,
TCG adaptation, and HackintARM platform integration are not implemented yet.

## Current status

- The normal OpenCore picker can discover an ARM64 EFI file when the test
  provider is present and firmware policy permits it.
- The provider currently verifies and stages the image, then executes a tiny
  native x86-64 code-page probe. It does **not** execute ARM64 guest code.
- Native x86-64 TCG was selected for the future in-process backend. No QEMU
  TCG code has been ported into the EFI process yet.
- HackintARM's platform devices and boot assumptions have not been integrated
  into this directory. They must be modeled behind explicit configuration and
  tested per device.
- `Bridge/` now contains a validated, versioned guest-to-host device-call ABI
  plus a host service dispatcher and unit checks. The dispatcher is not called
  by TCG yet, and no production device adapters or ARM64 guest call site are
  connected. Service IDs are reservations, not available guest features. Its
  EFI fixture passes under the local OVMF/QEMU test environment.
- `Tcg/` now contains an EFI-owned x86-64 JIT page allocator with explicit
  writable/non-executable and read-only/executable transitions. Its OVMF test
  executes and modifies a native x86-64 probe. This is a JIT memory primitive,
  not the QEMU TCG translator or ARM64 instruction execution.
- [HackintARM porting map](Docs/HackintARM-Porting-Map.md) records which parts
  are architectural references and which need a new x86-hosted implementation.
- [External project and plist map](Docs/External-Projects.md) compares
  HackintARM, ProjectMalum, Stambha, rv8 and ScarletNX, and defines when future
  machine/device settings are ready to expose.
- [TCG integration audit](Docs/TCG-Integration-Audit.md) records the QEMU 11.2
  source closure and the remaining in-process runtime design choices.
- [Hybrid x86 kext execution](Docs/Hybrid-Kext-Execution.md) explains why a
  normal Intel kext cannot be switched on inside an ARM64 XNU guest and what
  narrower host-device bridge could be built instead.
- `UEFI -> Arm64Runtime -> Mode` is implemented as `Disabled`, `Auto` or
  `Forced`. The default is `Disabled`; `Forced` still respects firmware policy
  and Secure Boot.
- HackintARM device and machine-profile controls are not implemented. There is
  no hardware-profile option until a provider can actually construct and test
  those devices.
- The benchmark harnesses currently use test fixtures and QEMU artifacts from
  the adjacent local `arm64-extension` checkout. They are research artifacts,
  not yet self-contained OpenCore tests or CI jobs.
- [Implementation status and next gates](Docs/Implementation-Status.md) tracks
  each work front, its current evidence and the next acceptance criterion.
- [Implementation roadmap](Docs/Implementation-Roadmap.md) sequences the
  runtime, device, boot, plist, compatibility and benchmark milestones.

## Planned layout

| Directory | Responsibility |
| --- | --- |
| `OpenCore/` | Small OpenCore adapter, protocol and future configuration API |
| `Tcg/` | QEMU TCG host adapter and ARM CPU execution integration |
| `Platform/` | ARM64 firmware, memory map, interrupt and device descriptions |
| `Bridge/` | Guest-to-host service-call ABI and request validation |
| `Tests/` | EFI and host regression fixtures with explicit expected results |
| `Benchmarks/` | Reproducible smoke and CPU workloads with raw data and summaries |
| `Docs/` | Boot flow, configuration semantics, limitations and contribution notes |

Directories are added with their first source or document. This avoids empty
placeholders that appear implemented in source browsers.

## Local benchmark entry points

```sh
python3 Arm64Runtime/Benchmarks/benchmark-smoke.py --runs 5 --warmups 1
python3 Arm64Runtime/Benchmarks/benchmark-cpu-isa.py --runs 5 --warmups 1
```

See [benchmark methodology and measurements](Benchmarks/README.md) and the
[merge checklist](CONTRIBUTING.md).
