# QEMU TCG in-process integration audit

Updated: 2026-12-30; source tree inspected: local QEMU 11.2.0.

This is a read-only source audit. No QEMU source was changed. The intent is to
make the next runtime design small enough to discuss and review before any
translator code is written.

## The selected direction

The host backend remains QEMU's native x86-64 TCG JIT, as previously selected.
That chooses the generated host-code backend; it does not yet choose the
embedding boundary, CPU lifecycle, memory API, or exception contract.

## Source closure visible in QEMU 11.2.0

| Layer | Source/build evidence | What an EFI embedding must supply or keep |
| --- | --- | --- |
| AArch64 decode and translation | `target/arm/tcg/meson.build` generates A64/SVE/SME decoders from `.decode` files and adds `translate-a64.c`, `translate-sve.c`, `translate-sme.c`, `cpu64.c`, `helper-a64.c` and architecture helpers. | Generated decode tables, target CPU state and helper registration. A single `translate-a64.c` file is not a callable standalone translator. |
| Generic TCG IR | `tcg/meson.build` adds `tcg.c`, `region.c`, `optimize.c`, op generators and the runtime. | TCG context lifecycle, temporary/IR storage, labels, helper calls, block finalization and error handling. |
| Native x86-64 code generation | `tcg/x86_64/tcg-target.c.inc` is compiled as a TCG backend. | Host ABI, relocations, helper call ABI, executable-page allocation, W^X transitions, code cache invalidation and instruction-cache synchronization. |
| CPU and TB execution | `accel/tcg/meson.build` brings in `cpu-exec.c`, `translate-all.c`, `translator.c`, runtime support, and (for system emulation) TLB and accelerator operations. `tcg-all.c` initializes page/TB state and TCG. | A supported `CPUState`/`CPUARMState` lifetime, TB lookup/flush behavior, exit reasons and a replacement for QEMU's accelerator/machine initialization. |
| Guest memory and faults | ARM translation uses QEMU load/store TCG ops and TLB helpers; softmmu pieces are part of the system source set. | A checked guest physical-memory API, alignment/fault semantics, permissions, MMIO exits and safe translation from guest offsets to EFI-owned RAM. |
| Platform services | ARM system helpers include system registers, exception level changes, timer, PSCI, debug and interrupt state. | An ARM CPU model/configuration, reset/entry state, exception delivery, timer and interrupt controller before a guest EFI can behave like the QEMU `virt` machine. |
| QEMU host substrate | QEMU sources include generated configuration headers and host utility/runtime dependencies; system build is composed as QEMU targets, not a freestanding EFI library. | Freestanding replacements or adapters for allocation, atomics, locks, logging, clocks, executable memory and other host services, with a reviewed dependency/license manifest. |

This closure explains why linking the built `qemu-system-aarch64` binary into
OpenCore is not the integration: it is a host executable, not an EFI library.
It also explains why the existing OpenCore bridge library is not a CPU
backend. It is a request validator/dispatcher with no TCG CPU state.

The first host-side primitive is now present at
[`../Tcg/X64JitCodePages.c`](../Tcg/X64JitCodePages.c). It provides a W^X page
lifecycle and has an EFI test under OVMF. It is intentionally not called a TCG
code cache: translation blocks, relocation, code ownership, serialization and
invalidation are not implemented.

## Smallest useful acceptance gate

Before a real guest EFI handoff, one X64 EFI process should:

1. initialize one ARM64 CPU through QEMU's AArch64 translator and x86-64 JIT;
2. run a bounded instruction sequence containing arithmetic, a conditional
   branch, a guest-RAM store and a load;
3. return a structured exit reason and check the changed guest register and
   RAM values; and
4. invalidate/re-run the translated block after changing guest code.

No second QEMU process, fabricated HVC syndrome, or native x86 code-page probe
passes this gate. Passing it still does not demonstrate an MMU, interrupt
controller, ARM64 EFI, Apple firmware, or macOS boot.

## Design choices still open

The native JIT choice is fixed. The following in-project decisions are now
made for the first prototype:

- use a narrow embedding boundary around QEMU's ARM translator and native
  x86-64 TCG backend;
- start with one CPU and a bounded flat guest-RAM window, returning explicit
  exits for unsupported or out-of-range operations;
- keep QEMU-generated decoder output pinned with its source revision and
  license notices so a normal OpenCore build does not need to run QEMU's
  generator; and
- keep the implementation in the separate OpenCore `Arm64Runtime/Tcg/` module
  with only a small OpenCore adapter.

These are prototype scope decisions, not a claim that the current code already
contains the translator. They deliberately make the first acceptance gate
smaller than a system emulator.

The alternatives considered were:

| Choice | Option A | Option B | Observable consequence |
| --- | --- | --- | --- |
| Translation scope | Keep QEMU's generic TCG block/CPU execution path and adapt its dependencies. | Add a deliberately narrow QEMU embedding API around the ARM translator and JIT for one CPU and bounded blocks. | A reuses more upstream behavior but pulls in more QEMU runtime; B narrows the initial ABI but creates an API that QEMU does not currently expose. |
| Guest memory | First gate is a flat, bounded RAM window with explicit exits for unmapped accesses. | Bring in QEMU softmmu/TLB behavior in the first gate. | A is easier to validate but cannot run general EFI code; B is closer to system emulation and has a substantially larger closure. |
| Generated decoder | Generate and check in the A64 decoder output from QEMU's build tooling. | Run QEMU's decoder generator as part of the extension build. | A gives a simpler firmware build but adds generated source maintenance; B tracks upstream generation but adds host build tools and reproducibility requirements. |
| Firmware build integration | Build the runtime as a separately licensed, separately tested component with a small OpenCore adapter. | Add QEMU source sets directly to the OpenCore EDK II build. | A isolates the merge surface but needs an EFI-compatible archive/toolchain bridge; B removes that bridge but increases coupling to both build systems. |

No QEMU upstream change or QEMU pull request is part of this plan. Source
reuse remains limited to individually audited files whose licenses permit
inclusion in the separate runtime module.

## Source locations

- `target/arm/tcg/meson.build`
- `accel/tcg/meson.build`
- `tcg/meson.build`
- `tcg/x86_64/tcg-target.c.inc`
- `accel/tcg/tcg-all.c`
- `AGENTS.md` and `docs/devel/llm-usage.rst` (contribution constraints)
