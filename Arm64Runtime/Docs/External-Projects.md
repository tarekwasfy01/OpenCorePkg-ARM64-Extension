# External ARM64 boot references

These projects are architecture references only. Their source, firmware, guest
images, QEMU machine models and graphics stack are **not integrated** into this
OpenCore prototype. The current OpenCore code only exposes an ARM64 EFI picker
handoff protocol; it does not execute ARM64 instructions or provide the
VMApple platform.

## Runtime and hardware-model references

The following projects are useful for different layers. Their architectures
are not interchangeable, and none supplies a ready-made set of OpenCore
hardware-spoofing keys.

| Project | Relevant design | What it can inform here | Boundary |
| --- | --- | --- | --- |
| [ProjectMalum](https://github.com/Cam396/ProjectMalum) | ARM64 macOS on a Raspberry Pi 5, with a board-specific translator/shim, drivers, and graphics path. | A board profile should describe real memory, timers, storage, network, display, and optional devices. Make each capability explicit and test it on the target. | It targets a real AArch64 BCM2712 board. Its translator and drivers do not model an x86 host or implement OpenCore's UEFI provider. The README lists security features that are absent, weakened, or disabled on that board; those are not safe defaults to copy. |
| [Stambha](https://github.com/garvitsurana271/stambha) | Bare-metal UEFI ARM64-to-x86 translation with host-specific GPU, Wi-Fi, sound, and other device support. | The closest reference for separating CPU translation from hardware adapters and for declaring host/device compatibility. Its per-device support and experimental states suggest reporting capabilities instead of pretending a device exists. | It is a separate Rust UEFI platform and runtime. Its drivers, boot flow, and configuration are not OpenCore modules. Any code reuse needs file-level license and dependency review. |
| [rv8](https://github.com/larkmjc/rv8) | RISC-V JIT, interpreter, soft MMU, full-system device interface, debugging and instruction profiling. | Layer boundaries and measurable CPU/MMU/device tests are useful when designing a small translator smoke suite. | It translates RISC-V, not AArch64, and its documented privileged ISA is old. Its translator is not an ARM64 backend. |
| [ScarletNX](https://github.com/scarletnx/ScarletNX) | ARM64 static recompilation into host modules with a runtime ABI and service translation. | AOT versus JIT tradeoffs and the need for an explicit guest/runtime ABI are useful reference points. | Its stated workload is applications and console/system ABIs, not an ARM64 XNU kernel boot in EFI. GPL-3.0-or-later code must not be copied into this extension without a separate license decision. |

The repositories state these top-level licenses: ProjectMalum MIT, Stambha
GPL-2.0, rv8 MIT, and ScarletNX GPL-3.0-or-later. These labels do not replace
checking the license and notices on each source file and dependency. This
document reuses no source code from them.

## Plist design for a future provider

The current supported ARM64 setting remains `UEFI/Arm64Runtime/Mode`:

| Key | Current values | Effect today |
| --- | --- | --- |
| `Mode` | `Disabled`, `Auto`, `Forced` | Controls ARM64 picker discovery and dispatch to an installed provider. It does not configure a CPU, virtual machine, device, or spoofed Apple chip. |

Do not add a selectable profile or per-device toggle until a provider can
construct the corresponding capability and a fixture can verify it. When that
gate is met, keep settings grouped by behavior instead of one flat list:

1. **Runtime** — backend and execution policy, including JIT/interpreter only
   if both are actually built and testable.
2. **Machine profile** — a named, versioned guest machine description with RAM
   map, CPU feature set, timers, interrupt controller, firmware entry contract,
   and device inventory.
3. **Devices** — per-device enablement and supported parameters, with explicit
   unavailable/experimental status. PCI IDs or SMBIOS values alone must never
   imply a functional device.
4. **Security** — explicit, conservative behavior. Do not expose fake T2/SEP
   claims or settings that silently disable signature checks or Secure Boot.
5. **Diagnostics** — serial/boot logging and counters that can be correlated
   with benchmark artifacts.

The default profile must retain ordinary OpenCore behavior. Unsupported keys
should fail schema validation or be omitted, not be accepted as inert
placeholders. This keeps future configuration reviewable and avoids plist
files that claim a hardware stack the runtime does not provide.

## QEMU `vmapple` and Ambrosia

Upstream QEMU's [`vmapple` machine](https://www.qemu.org/docs/master/system/arm/vmapple.html)
models the VMApple device platform exposed by Apple's Virtualization.framework.
Its documented boot path uses Apple's `AVPBooter.vmapple2.bin`, the VM's
preinstalled root disk and trimmed auxiliary disk, and the VM UUID/ECID. It is
a machine model plus a boot chain, not a plist-based hardware identity spoof.
The upstream guide describes the Apple-Silicon/HVF path; the x86-64 experiment
builds a separate QEMU fork with TCG-specific changes.

[Ambrosia](https://github.com/steelbrain/ambrosia) is the alternative boot
firmware used by the experiment below. QEMU loads `ambrosia.bin` with `-bios`
in place of AVPBooter. Ambrosia reads the existing guest disk, prepares its
kernel collection, device tree and boot arguments, and enters the kernel as
iBoot would. AVPBooter and iBoot do not run. Ambrosia boots an already-installed
guest; it does not install macOS or boot Recovery.

## x86-64 Linux + TCG experiment

[`steelbrain/experiment-macOS-arm64-on-linux-x86`](https://github.com/steelbrain/experiment-macOS-arm64-on-linux-x86)
is a scripts-and-pins repository. Its build script fetches and builds the
following sources; it does not patch the guest image:

| Source | Pinned commit |
| --- | --- |
| [`reims-vgpu`](https://github.com/steelbrain/reims-vgpu/tree/6179228984e33c643799b2249f5a5f6bea1d1fac), `development` | `6179228984e33c643799b2249f5a5f6bea1d1fac` |
| [`qemu-reims-vgpu`](https://github.com/steelbrain/qemu-reims-vgpu/tree/b95dc452f7087ec21c9bb3787518a81aee53e62a), as `reims-vgpu/vendor/qemu` | `b95dc452f7087ec21c9bb3787518a81aee53e62a` |
| [`metal2vulkan`](https://github.com/steelbrain/metal2vulkan/commit/30cadd8dda54670522e0d9dce59205fe7c84a023) | `30cadd8dda54670522e0d9dce59205fe7c84a023` |
| [`Ambrosia`](https://github.com/steelbrain/ambrosia/tree/db6aa658fef8f20097d6a24fe85536bfecfc15d8), v0.1.2 | `db6aa658fef8f20097d6a24fe85536bfecfc15d8` |

The repository supplies orchestration rather than one monolithic bootloader:
`scripts/build.sh` builds QEMU with TCG and `reims-graphics-pci`, `ambrosia.bin`,
and a `Config.cpio` bundle with the early-console module and Reims kexts;
`scripts/check-host.sh` checks machine/TCG/GPU/udmabuf prerequisites, and
`scripts/boot-ambrosia.sh` starts the guest. The experiment README reports 15
boot-check cases, including login and desktop/graphics checks.

The runner boots an installed Apple-Silicon-created VM. It needs `disk.img`,
`aux.img` (or its trimmed form), and the VM ECID. It does not create that guest
or provide Recovery installation. Host requirements include x86-64 Linux,
QEMU TCG, a working Vulkan driver, and usable `/dev/udmabuf`; reims-vgpu maps
shared guest RAM through udmabuf for its graphics device. The experiment's
README reports 7.3 GiB in its build work tree, plus 2.7 GiB for its Rust
toolchains and Cargo cache. That older pinned build was not run here: the
installed QEMU 11.2.0 binary has TCG but does not register a `vmapple` machine,
and internal free space was about 2.3 GiB during the check, below the README's
reported 10 GiB build requirement. The workspace also has no prepared guest
images. The newer `reims-ctl` IPSW route can create those images on an eligible
Linux host, but the required Linux/Vulkan/udmabuf environment is absent here.

## Newer reims-ctl route and host boundary

The current [`reims-vgpu` project](https://github.com/steelbrain/reims-vgpu)
has grown beyond the older experiment runner above. Its `reims-ctl` can create
an Apple-silicon guest from an Apple IPSW on x86-64 Linux, so the operator does
not need to bring an already-installed `disk.img`, `aux.img`, and ECID. The
older `experiment-macOS-arm64-on-linux-x86` scripts still use that prepared
VM format; these are two different workflows. The current reims-vgpu path
builds its own QEMU `vmapple` machine, Ambrosia firmware, and graphics device.

The current support notes say x86-64 Linux can run Apple-silicon macOS 14 and
later under TCG (or Rootstock where that path is available), and that the
Reims GPU path requires Linux 7.2 or newer and Vulkan/udmabuf support. Its
macOS-host ARM guest path requires Apple silicon and macOS 26 or newer. This
workspace is an Intel Mac on macOS 25.6, so installing the Mac build does not
provide the ARM guest path here. The `reims-ctl` IPSW route is the more current
candidate for a suitable Linux x86 host; the older prepared-image recipe is
still useful for reproducing the project's pinned benchmark report.

A local attempt to enable only stock QEMU 11.2's `vmapple` Kconfig for TCG
failed during Meson configuration: `VMAPPLE` selects `MAC_PVG_MMIO`, while that
symbol depends on `MAC_PVG`; stock QEMU sets `MAC_PVG` only for an available
HVF target. I restored the stock QEMU source and regenerated its original
build configuration. This confirms that the Reims branch's graphics backend
and its build integration are part of the port, not optional OpenCore settings.

### QEMU changes recorded by the experiment

The experiment says these machine changes are already in its pinned
`vendor/qemu` fork; they are QEMU device/CPU behavior, not OpenCore settings:

| Change | Purpose |
| --- | --- |
| [`a52f4a20`](https://github.com/steelbrain/qemu-reims-vgpu/commit/a52f4a20) | Allow `vmapple` without HVF, default to the TCG-supported `max` CPU, set the guest timer frequency (`CNTFRQ`) to the 24 MHz Apple timebase, and answer pointer-authentication SMCCC calls sent over **HVC** as unsupported. |
| [`58a6f887`](https://github.com/steelbrain/qemu-reims-vgpu/commit/58a6f887) | Add an unimplemented device at MMIO doorbell `0x4ffff8` that ignores the guest's DMA request write instead of raising an external abort that panics macOS 27.0.1. |
| [`d2bd3447`](https://github.com/steelbrain/qemu-reims-vgpu/commit/d2bd3447) | Disable SME by default for `vmapple` under TCG; the experiment notes macOS 14.6.1 can panic while sizing SME state. |

The published table identifies HVC/SMCCC handling, not a separate SMC-specific
fix. Keep those names distinct when describing the implementation.

### Published performance (external context only)

These are author-reported results for a Ryzen 7 8745H with Radeon 780M on
CachyOS/Linux, QEMU TCG, four vCPUs and an installed guest. Each row is the
experiment's boot check, including the guest desktop/graphics check:

| Guest | SSH login after QEMU start | Metal app during 10 s | Whole check |
| --- | ---: | ---: | ---: |
| macOS 27.0.1 | 115.9 s | 172 presented, 30 dropped; 24.5 fps | 9 min 7 s |
| macOS 27.2.1 | 123.5 s | 238 presented, 168 dropped; 56.6 fps | 8 min 50 s |

These numbers are not apples-to-apples with this project's one-CPU EFI
microbenchmarks or picker smoke tests. They describe the full external TCG VM
and graphics path, on different hardware and software. Do not use them as an
estimate of an in-process OpenCore runtime's slowdown.

## Integration boundary and licensing

The published experiment places `vmapple` CPU, timer and device changes in its
pinned QEMU fork, Ambrosia in the firmware slot, and graphics in a QEMU PCI
device backed by Linux/Vulkan/udmabuf. Those pieces do not become available by
adding picker modes to OpenCore. A future OpenCore adapter would still need a
working ARM64 execution provider and a platform/boot implementation before it
could hand off a macOS kernel.

The referenced trees have different licenses. Ambrosia, reims-vgpu and
metal2vulkan each offer `GPL-2.0-or-later OR LGPL-3.0-or-later`; QEMU has
per-file and dependency notices, and its TCG is not under one blanket license.
Audit the selected files and preserve their notices in any separate runtime
module. No third-party source or guest image is copied by this note.

## References

- [QEMU VMApple machine documentation](https://www.qemu.org/docs/master/system/arm/vmapple.html)
- [Experiment README and source pins](https://github.com/steelbrain/experiment-macOS-arm64-on-linux-x86/blob/master/README.md)
- [Ambrosia firmware and boot flow](https://github.com/steelbrain/ambrosia)
- [reims-vgpu architecture](https://github.com/steelbrain/reims-vgpu)
- [QEMU per-file license guidance](https://github.com/qemu/qemu/blob/master/LICENSE)
- [ProjectMalum](https://github.com/Cam396/ProjectMalum)
- [Stambha](https://github.com/garvitsurana271/stambha)
- [rv8](https://github.com/larkmjc/rv8)
- [ScarletNX](https://github.com/scarletnx/ScarletNX)
