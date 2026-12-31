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
