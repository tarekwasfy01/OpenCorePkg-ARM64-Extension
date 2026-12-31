# GICv3 model

The model provides one CPU interface and up to 128 interrupt IDs. It supports
Group 1 enablement, priorities, pending and active bits, level inputs, SGI1R
for CPU 0, SPI routing to CPU 0, and combined acknowledge and EOI. The virtual
timer feeds PPI 27. The runtime exposes the distributor and redistributor
through the MMIO bus and handles the supported ICC system registers.

This is a partial model. Secure groups, multiple CPUs, LPIs, ITS, virtualization
interfaces, full register reset values and edge/level configuration are not
implemented. A guest requiring these features needs additional work.

Run the host test from the repository root.

```sh
cc -std=c11 -Wall -Wextra -Werror Arm64Runtime/Platform/Gic/{GicV3.c,Test.c} -o /tmp/oc-gic-test
/tmp/oc-gic-test
```

The EFI regression test is `Arm64Runtime/Tcg/Tests/run-efi.sh`.
