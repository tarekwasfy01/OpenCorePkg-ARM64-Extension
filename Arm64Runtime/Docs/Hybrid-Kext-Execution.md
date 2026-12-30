# Hybrid x86-64 kernel extension execution: feasibility and safe scope

## Decision

Do not add an `EnableLegacyX64Kexts` plist switch yet. The current OpenCore
runtime has no ARM64 CPU execution engine, no guest-kernel ABI bridge, and no
x86 XNU instance. A switch would claim a capability that does not exist.

The suggested design can be narrowed to a host-call bridge for a small,
explicit device ABI, but it cannot load a normal x86-64 macOS kernel extension
into an ARM64 XNU kernel by adding a stub and an `HVC` call.

## Why the proposed call path is incomplete

An x86-64 kext is compiled for and linked against an x86-64 XNU kernel. Apple
describes kexts as kernel code that must support the kernel's architecture;
kexts on Apple silicon must support `arm64e`. An x86-64 image cannot be
registered as an ordinary arm64e kernel collection member.

In this project, the ARM64 CPU would be a TCG guest. An `HVC` executed by that
guest is an instruction handled by the ARM CPU model; it does not automatically
enter a native x86 macOS kernel. The emulator could define an exit callback,
but that callback would run in the x86 OpenCore/TCG host context. OpenCore is
not an x86 XNU kernel and does not provide the kernel objects and services that
the kext expects.

The bridge would need a stable ABI for every crossing, including at least:

- IOKit object lifetime, class metadata, virtual methods and callbacks;
- locks, work loops, timers, interrupts, thread scheduling and cancellation;
- kernel allocation, mappings, DMA and IOMemoryDescriptor ownership;
- PCI configuration and MMIO access, including reset and power-management
  paths;
- error codes, completion ordering, teardown and panic/recovery behavior.

Passing `X0-X7` into x86 registers only handles a narrow calling convention.
It does not translate object layouts, function pointers, lock ownership, page
tables, DMA addresses, or the kernel APIs behind those calls. A 4 KiB host page
and a 16 KiB guest page also require explicit guest-to-host mapping and DMA
rules; they are not made compatible by changing pointer values. Shared memory
needs specified acquire/release and cache-maintenance behavior at each bridge.

The performance claim of “100% native speed” is also unsupported. Any device
operation that calls across the bridge must exit translated execution, validate
and marshal state, invoke the x86 routine, and return to the guest. The rate
depends on call frequency, data volume, device access and synchronization.

## What can be supported

| Goal | Practical implementation | Plist control |
| --- | --- | --- |
| Run a legacy driver in ARM macOS | Port and rebuild it for the guest's supported ARM64 ABI; where applicable, use a DriverKit system extension. | No CPU-translation mode is needed. Normal guest driver configuration applies. |
| Keep hardware support from an x86 driver | Implement the device in the x86-hosted machine and expose a documented guest device ABI; provide a guest ARM64 driver or use an existing guest driver for that device. | A device/backend enable switch can be added after the backend and guest ABI pass tests. |
| Keep a full x86 kernel environment for a legacy driver | Run a separate x86 OS/VM and broker the physical device or service between guests. This is a separate kernel environment, not an x86 kext loaded by ARM XNU. | Configure the separate VM/device broker outside the ARM64 kext loader. |
| Reuse x86 user-space software | Use an OS-level user-space translator where the guest OS supplies one. This does not execute x86 kernel extensions. | User-space policy belongs to the guest OS. |

## Conditions for revisiting a host-call bridge

A future bridge proposal needs all of these before a plist option is useful:

1. A concrete kext and a list of the exact kernel calls it makes.
2. A guest ARM64 front end or stub with a versioned, bounded message ABI.
3. Host-side operations that do not dereference guest kernel objects as host
   pointers and do not call x86 XNU symbols that are absent from this process.
4. Explicit ownership for buffers, DMA, interrupts, concurrency, timeouts and
   device removal.
5. A threat model for untrusted guest calls and validation of every pointer,
   length, handle and operation before host execution.
6. Functional tests against a fake device first, then a real device backend;
   benchmark results must include bridge overhead and must not claim native
   performance without measurements.

If the needed host implementation requires x86 XNU internals, the design must
move to a separate x86 kernel/VM rather than pretending OpenCore or TCG is that
kernel.

## Apple references

- [Implementing drivers, system extensions, and kexts](https://developer.apple.com/documentation/systemextensions/implementing-drivers-system-extensions-and-kexts): architecture and kernel-code requirements for kexts, including `arm64e` on Apple silicon.
- [System Extensions and DriverKit](https://developer.apple.com/documentation/systemextensions): user-space driver and system-extension model.
- [Building a universal macOS binary](https://developer.apple.com/documentation/apple-silicon/building-a-universal-macos-binary/): architecture slices and Rosetta context for user-space binaries.

## Project status

This is a feasibility decision, not an implementation. The provider and
ARM64-TCG engine are still missing. No x86 kexts are loaded, translated,
bridged, or run by this branch, and no kext-related plist switch is exposed.
