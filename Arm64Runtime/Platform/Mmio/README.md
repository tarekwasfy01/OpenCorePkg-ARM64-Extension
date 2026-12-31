# Physical MMIO

The bus maps bounded, non-overlapping physical ranges to device callbacks.
The runtime translates guest virtual data addresses before consulting the
bus. Registered devices take precedence over RAM. Instruction fetches
remain RAM-only. The caller owns the bus and its device contexts.

The VMApple DMA doorbell at `0x004ffff8` accepts writes without answering
the request and returns zero on reads. This follows the behavior described
in [QEMU commit 58a6f887](https://github.com/steelbrain/qemu-reims-vgpu/commit/58a6f887).
The mapping must be registered explicitly.

The OVMF runtime test issues guest loads and stores through stage-1 tables
to the doorbell. The bus does not yet implement a GIC, PCI, storage or
graphics. Run the host checks with

```sh
cc -std=c11 -Wall -Wextra -Werror Arm64Runtime/Platform/Mmio/Bus.c \\
  Arm64Runtime/Platform/Mmio/VmappleDoorbell.c Arm64Runtime/Platform/Mmio/Test.c \\
  -o /tmp/oc-mmio-test
/tmp/oc-mmio-test
```
