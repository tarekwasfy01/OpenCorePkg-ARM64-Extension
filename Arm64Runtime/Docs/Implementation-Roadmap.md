# ARM64 OpenCore implementation roadmap

Updated: 2026-12-30

## Goal

Keep the normal OpenCore picker and configuration workflow, then dispatch a
selected ARM64 EFI image to an in-process x86-64 runtime. The runtime must run
real ARM64 instructions through QEMU's ARM translator and native x86-64 TCG
JIT before any macOS boot claim is made. Platform devices and settings are
added only when they have an implementation and a passing test.

## Current starting point

- OpenCore has the picker/config handoff and a separate bridge ABI library.
- The new TCG area has an X64 EFI page allocator with W^X transitions. An OVMF
  probe runs and modifies native x86-64 code from those pages.
- A boot-services prototype executes a limited A64 subset using QEMU decoder and x64 emitter primitives. It bypasses TCG IR and is not connected to the picker or a system machine.
- No ARM64 guest firmware, virtual machine model, Apple restore boot chain,
  or production device adapter is connected.

## Ordered milestones

### 0. Keep the baseline reproducible — current

**Work:** preserve the existing OpenCore picker/config behavior and fixtures;
record the XCODE5 build and OVMF baseline.

**Pass gate:** picker/policy tests, bridge host tests, bridge EFI fixture, JIT
page EFI fixture, and OpenCore X64 XCODE5 build pass. Keep the unrelated
`Kext-AOT-Probe.md` worktree file out of commits unless separately requested.

### 1. Freeze the in-process runtime ABI

**Work:** specify one provider context, one ARM64 CPU state, bounded guest RAM,
one block execution call, and explicit return reasons. Define host callbacks
for allocation, permission changes, checked guest RAM access, diagnostics,
and teardown. Pin the exact QEMU source revision and make a per-file license
manifest for the code used by the separate runtime module.

**Pass gate:** ABI document and headers agree; malformed ranges and unsupported
exit reasons are rejected; the implementation remains isolated under
`Arm64Runtime/Tcg/` with a minimal OpenCore adapter.

### 2. Connect QEMU ARM translation to the x86-64 JIT

**Work:** include the AArch64 decode tables and translator path needed for the
first bounded block. Connect QEMU TCG IR generation, the x86-64 backend, helper
calls, and the new EFI code-page lifecycle. Keep generated decoder output
pinned and reproducible. Do not copy a system QEMU executable into EFI.

**Pass gate:** one X64 EFI process executes a small ARM64 sequence containing
arithmetic, a conditional branch, a store, and a load. It reports expected ARM
register and guest RAM values. The test must use the QEMU translator/JIT in
that same process; a second VM or hand-coded x86 probe does not pass.

### 3. Make the CPU loop and code cache reliable

**Work:** add bounded translation blocks, exit reasons, block ownership,
guest-code invalidation, writable/executable transitions, host-code
serialization, and deterministic reset/teardown. Start single-core only.

**Pass gate:** repeated execution and self-modifying guest code produce
correct results; invalid blocks are never executed; allocation, permission,
and invalidation failures return cleanly to the picker/test harness.

### 4. Add ARM exceptions and memory translation

**Work:** implement ARM64 exception entry/return, system register state needed
by EFI, alignment and access faults, and then the translation-table/TLB subset
required by an ARM64 EFI guest. Keep the first RAM map flat and bounded; add
MMU support behind explicit tests rather than silently treating virtual
addresses as physical addresses.

**Pass gate:** instruction, branch, system-register, exception, RAM boundary,
permission, and page-table fixtures pass; fault records identify PC, syndrome,
address, and exit reason.

### 5. Handoff an ARM64 EFI guest

**Work:** implement reset state, entry registers, EFI memory map and service
boundary, serial diagnostics, and return-to-picker behavior. Keep the ARM64
guest independent from the x86 OpenCore address space except through checked
interfaces.

**Pass gate:** an ARM64 EFI fixture starts from the normal OpenCore picker
entry, executes in the same process, prints its success marker, and returns or
exits deterministically. Test Disabled, Auto, Forced, missing provider,
malformed image, policy denial, and guest fault paths.

### 6. Build a machine profile and device layer

**Work:** use HackintARM, Stambha, and Malum as design references for explicit
machine/device contracts. Implement one device at a time: timer/interrupt
controller, serial, block storage, then network and input. Record the guest
visible register/queue layout, DMA bounds, interrupts, reset behavior, and
backing service for each. Treat an SMBIOS or PCI identity as metadata only.

**Pass gate:** every enabled device has a guest-side probe or driver test and
reports real capability. Unsupported devices remain absent or explicitly
unavailable; no fake T2/SEP or native-passthrough claims.

### 7. Add a macOS ARM64 boot chain

**Work:** identify an authorized Apple ARM64 restore image and the compatible
firmware/auxiliary inputs for the selected machine. Keep Apple's signature and
boot-policy checks enabled. Add boot logging for each stage: firmware, Apple
bootloader, kernel collection, kernel start, Recovery readiness, installer.

**Pass gate:** report each stage separately. “boot.efi started” and synthetic
EFI success are not Recovery. Recovery passes only when the authenticated
kernel is running and Recovery readiness is observed. A macOS desktop is a
separate later gate.

### 8. Add capability-backed plist profiles

**Work:** extend the current `UEFI/Arm64Runtime/Mode` only as provider
capabilities land. Keep proposed groups small and typed:

| Group | Candidate controls | Add only after |
| --- | --- | --- |
| Runtime | backend, execution budget, code-cache limit, diagnostics | TCG/JIT and bounds tests pass |
| Machine | named/versioned profile, RAM map, CPU features, timer and interrupt model | ARM EFI fixture boots under the profile |
| Devices | per-device enablement and supported parameters | that device has a tested guest contract and adapter |
| Security | supported policy choices with conservative defaults | behavior is implemented and policy tests pass |
| Compatibility | narrowly scoped quirk switches | a reproducible guest failure and regression fixture exist |

**Pass gate:** `Sample.plist`, `SampleCustom.plist`, schema, parser, defaults,
documentation, and tests agree. Unknown/unsupported settings must not be
accepted as inert promises. Existing OpenCore settings keep their current
meaning.

### 9. Treat legacy Kexts as separate service integrations

**Work:** do not build a generic x86 Kext loader. For each requested device,
decide whether the useful host function can be exposed through a narrow bridge
and paired with an ARM64 guest-native driver. Define object ownership,
callbacks, buffers, locking, DMA, interrupt delivery, and teardown for that
device. Add a plist toggle only after the service and guest driver exist.

**Pass gate:** a named device operation works end-to-end through the bridge in
the ARM64 guest and passes negative/range/lifecycle tests. This does not claim
that arbitrary Intel kernel extensions run against ARM64 XNU.

### 10. Add graphics and performance evidence

**Work:** implement display transport first, then an acceleration path only
with a compatible guest driver and a tested host API. Keep display transport,
GPU acceleration, shader translation, and host presentation as separate
features. Add repeatable CPU, memory, storage, network, graphics, and boot-time
benchmarks as each component becomes available.

**Pass gate:** publish raw results, host/firmware/tool versions, workload,
warm-up, run count, median, spread, and correctness checks. Compare native x86
work, standalone QEMU, and the integrated runtime only when they run equivalent
workloads. Picker timings are not CPU-translation throughput.

## Work rules for this plan

- Land one coherent step per commit; compile and run its focused fixture before
  moving to the next gate.
- Keep `Arm64Runtime/` self-contained where practical and keep OpenCore core
  changes limited to the picker/config adapter.
- Preserve source license headers, exact upstream revisions, notices, and
  generated-source provenance for every imported component.
- Do not add a plist switch to advertise a feature that has no provider
  implementation.
- Do not claim ARM64 execution, Recovery, or macOS boot from a native x86 code
  page probe or a separate QEMU VM.

## Next concrete task

The JIT page lifecycle is complete as a standalone host primitive. The first
ABI header and QEMU source/license manifest now exist, with compile-time ABI
layout checks in the EFI fixture. Next is to pass that compile fixture, then
implement the smallest QEMU translator/JIT block that passes Milestone 2. No
machine device or additional hardware-profile plist setting should be added
before that CPU gate.
