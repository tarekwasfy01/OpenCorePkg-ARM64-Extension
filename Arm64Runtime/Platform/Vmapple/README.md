# VMApple platform adaptations

The [steelbrain experiment](https://github.com/steelbrain/experiment-macOS-arm64-on-linux-x86)
reports macOS 27 desktop checks on Linux with its pinned QEMU, Ambrosia and
Reims vGPU. It requires an installed ARM VM and auxiliary storage. This
runtime does not yet implement that complete machine or boot firmware.

The [QEMU change a52f4a20](https://github.com/steelbrain/qemu-reims-vgpu/commit/a52f4a20)
describes the 24 MHz timer and unsupported pointer-authentication SMCCC
calls under TCG. `Smccc.c` implements the latter as an opt-in runtime
behavior for HVC #0 and function IDs 0xC1000000–0xC10000FF. Other HVCs
continue to the caller. Configure the timer separately with
`Arm64TcgRuntimeSetTimer (Runtime, 24000000)` and advance it with elapsed
ticks from the machine clock. The virtual timebase must match the guest
device tree. The doorbell model lives in `../Mmio/VmappleDoorbell.c`.

Run the host filter tests from the repository root.

```sh
cc -std=c11 -Wall -Wextra -Werror Arm64Runtime/Platform/Vmapple/{Smccc.c,TestSmccc.c} -o /tmp/oc-smccc-test
/tmp/oc-smccc-test
```

The EFI regression test also executes HVC with the option disabled and
enabled and verifies that unrecognized IDs still exit. These checks do not
establish an Apple firmware or macOS boot.

## Composed firmware runner

`ConfigPage.c` builds the 64 KiB config window using the layout in
[the pinned QEMU fork](https://github.com/steelbrain/qemu-reims-vgpu/blob/b95dc452f7087ec21c9bb3787518a81aee53e62a/hw/vmapple/cfg.c).
The fork places serial, region, model and SoC strings at 0x500, 0x520,
0x540 and 0x584. `Machine.c` composes the UART, GIC, RTC, BDIF,
doorbell and SMCCC handling. `Run.c` starts the firmware at 0x100000 with
RAM at 4 GiB. The caller owns the firmware window, RAM, config page and
callbacks. The firmware must already be authorized and copied into the window.

`EfiBlock.c` exposes two explicitly supplied read-only EFI Block I/O
protocols as root and auxiliary storage. The caller supplies an aligned
bounce buffer. Device writes, PCIe/virtio, AES, graphics, multiple CPUs,
a real-time scheduler and post-boot-services ownership remain unimplemented.
The runner is not connected to the OpenCore picker and cannot boot macOS.

The smoke harness uses the same runner. It reports BDIF read counts and
fails its disk gate if a sufficiently long run performs no successful read.
The instruction clock is deterministic and is unsuitable for measuring
guest wall time. The TSC measurement includes runner initialization and
teardown. Test with the pinned Ambrosia firmware and a synthetic GPT image
using `Tcg/Tests/run-efi.sh`. The test firmware must provide the UEFI
Memory Attribute Protocol for W^X JIT pages.

Host config layout test

```sh
cc -std=c11 -Wall -Wextra -Werror \
  Arm64Runtime/Platform/Vmapple/{ConfigPage.c,TestConfigPage.c} -o /tmp/oc-config-test
/tmp/oc-config-test
```
