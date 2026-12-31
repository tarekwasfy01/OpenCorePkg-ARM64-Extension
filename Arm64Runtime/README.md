# OpenCore ARM64 runtime extension

This directory is the isolated development area for the x86-64 OpenCore to
ARM64 runtime work. The current upstream-facing prototype adds a protocol
header and a picker handoff hook. Configuration plumbing, runtime execution,
TCG adaptation, and HackintARM platform integration are not implemented yet.

## Current status

- The OpenCore picker can route ARM64 EFI entries to a registered boot
  provider. No complete macOS ARM64 boot provider is available yet.
- `UEFI -> Arm64Runtime -> Mode` supports `Disabled`, `Auto` and
  `Forced`. The default is disabled and firmware policy remains enforced.
- The bounded runtime supports selected A64 instructions, stage-1 page
  tables and restricted EL1 exceptions. An optional CLANGPDB build uses
  QEMU TCG IR and its x86-64 JIT. OVMF tests execute the EDK-built libraries.
- The full system CPU, device models, Apple boot chain and post-boot
  runtime remain incomplete. macOS 27 Recovery and desktop have not booted.
- [TCG build and runtime tests](Tcg/Qemu/Port/README.md) document the
  experimental build switch and the remaining limitations.
- [Stage-1 and exception model](Tcg/Mmu/README.md) describes the supported
  memory and execution state.
- [HackintARM porting map](Docs/HackintARM-Porting-Map.md) and
  [external project map](Docs/External-Projects.md) describe device work.
- [Hybrid x86 kext execution](Docs/Hybrid-Kext-Execution.md) describes
  compatibility boundaries. Arbitrary Intel kext execution is unavailable.
- [Implementation roadmap](Docs/Implementation-Roadmap.md) tracks the
  remaining boot, device, configuration and benchmark work.
- [Benchmarks](Benchmarks/README.md) distinguish picker, standalone QEMU
  and synthetic runtime measurements from macOS boot results.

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
