# HackintARM porting map for x86 OpenCore

## Purpose

This note maps the local HackintARM checkout to the ARM64 runtime extension.
It separates components that can inform the design from components that can
run unchanged in an x86-64 OpenCore process. The distinction matters because
the proposed runtime is an x86-hosted AArch64 machine, while HackintARM's
Gatehouse and Trestle execute as AArch64 firmware and EL2 code.

## Execution models

### OpenCore ARM64 runtime target

```text
x86-64 UEFI firmware
  -> OpenCore X64 picker
  -> ARM64 runtime provider (not implemented yet)
  -> AArch64 CPU translated by x86-64 TCG JIT
  -> emulated guest firmware and platform devices
  -> ARM64 boot.efi / recovery environment
```

The provider must keep the original OpenCore selection and boot arguments,
then create a guest CPU, guest memory map, interrupt and timer model, and the
devices expected by the selected ARM64 EFI image. Merely changing SMBIOS,
device properties, or a displayed CPU model does not create that machine.

### HackintARM reference model

```text
x86-64 Linux + QEMU TCG (QEMU target)
  -> AArch64 QEMU machine / EDK2
  -> Gatehouse (AArch64 UEFI loader)
  -> Trestle (AArch64 EL2 platform and device layer)
  -> XNU at EL1
  -> Lantern paravirtual graphics path
```

HackintARM's public bring-up notes describe this QEMU `virt` route. Gatehouse
and Trestle are guest-side ARM code in that system. They do not provide an
x86 EFI-compatible CPU translator that can be dropped into OpenCore.

## Component map

| HackintARM component | Useful reference for this project | Directly reusable inside x86 OpenCore? | Porting work |
| --- | --- | --- | --- |
| `gatehouse/` | Boot flow, guest handoff, device tree and boot arguments | No. It runs as AArch64 firmware and assumes the ARM machine below it. | Reuse the observable boot contract; build a host-side guest loader/firmware boundary. |
| `trestle/` | PCI/virtio layouts, interrupts and guest-visible device behavior | No. It relies on EL2, stage-2 translation, ARM system registers and GIC behavior. | Reimplement the needed guest-visible devices behind a new x86-hosted machine interface, or bring in QEMU's corresponding device models. |
| `qemu/` and `third_party/reims-vgpu/vendor/qemu` | QEMU TCG and machine integration reference | Not as an EFI application. QEMU's system process uses host OS facilities and a larger machine model. | Identify and port a minimal TCG CPU/JIT dependency closure plus the required guest machine services. |
| `lantern/`, `service/` | Paravirtual graphics protocol and host rendering path | No direct firmware integration. Lantern relies on a host service and graphics APIs. | Defer graphics until CPU, firmware, storage and serial boot work; define a separately testable display backend. |
| `kexts/` | macOS-side driver and platform contracts | Not executable by OpenCore. These are guest kernel extensions. | Only consider guest kexts after a guest can boot and the device ABI is stable. |
| `machines/` | Machine configuration and platform inventory | The data model is useful; the ARM machine implementation is not. | Translate each field into an explicit OpenCore plist field only when its behavior exists and has tests. |

## Hardware claims and limits

HackintARM's device layer supplies actual guest-visible PCI, virtio, interrupt,
storage, security and graphics behavior. These are not just product strings or
T2 identifiers. In particular, changing SMBIOS or device properties cannot
create a SEP, Secure Enclave, storage controller, GIC, or paravirtual GPU.
Any security-device claim must be backed by an implemented device protocol and
guest-visible tests; do not label a placeholder as T2 or SEP emulation.

“Bare-metal TCG” here can only mean that the TCG host code runs directly in
the x86 firmware process on the physical x86 CPU. The translated AArch64 guest
is still an emulated machine. It does not get native ARM execution or native
passthrough of devices that the host does not implement.

## Port sequence and acceptance checks

1. **Freeze the provider ABI.** Keep OpenCore's picker adapter small. Specify
   guest memory ownership, entry arguments, return/error behavior, and Secure
   Boot policy before adding the translator.
2. **Port the CPU core alone.** Build a freestanding x86-64 TCG JIT slice with
   an explicit QEMU source/license manifest and firmware allocation/cache
   callbacks. Test arithmetic, exceptions, branches, page boundaries and
   writable/executable transitions in an EFI test image. No macOS claim at
   this stage.
3. **Add machine services incrementally.** Implement guest RAM, exception
   vectors, timers, interrupt controller, serial, PCI configuration and a
   block device. Run a small ARM64 EFI fixture after each service; retain
   per-device logs and deterministic expected results.
4. **Connect one picker entry.** Select an ARM64 EFI image from the existing
   picker entry and pass it to the provider. Test disabled, auto, forced,
   policy-denied, provider-missing and malformed-image cases. The default
   configuration must retain current x86 behavior.
5. **Boot Apple's ARM64 firmware chain.** Use only firmware and restore assets
   the user is authorized to supply. Add the Apple boot firmware and auxiliary
   images required by the chosen machine model; test firmware, `boot.efi`,
   Recovery and installer stages separately.
6. **Port HackintARM device contracts one at a time.** Add a plist option only
   alongside a real provider capability and its passing fixture. Keep storage,
   network, input, security and graphics profiles independent so one failing
   device cannot silently change the others.
7. **Benchmark after execution exists.** Compare identical guest workloads
   through the in-process provider, stand-alone QEMU TCG, and a native x86
   control. Report startup, CPU, memory and I/O separately. Picker-only timings
   are not translation measurements.

## Current status

The OpenCore branch has only the picker-side protocol/configuration hook and
an x86 native code-page provider probe. It does not contain a TCG JIT, guest
CPU model, guest machine, HackintARM device model, ARM64 boot firmware, or
Recovery boot path. The QEMU TCG comparisons in the benchmark report are
stand-alone guest tests and do not close these gaps.

This map intentionally does not copy Gatehouse, Trestle, or QEMU source. A
source port must identify the exact upstream revision, source files, license
headers, required notices, and the firmware substitutions in separate commits
before it can be considered merge-ready.

## Local reference files

- HackintARM overview: `../../../HackintARM/README.md`
- HackintARM boot record: `../../../HackintARM/docs/bringup.md`
- HackintARM device/back-end guide: `../../../HackintARM/docs/backends.md`
- HackintARM bare-metal requirements: `../../../HackintARM/docs/baremetal.md`
- Current OpenCore runtime status: `../README.md`
- Benchmark limitations: `../Benchmarks/README.md`
