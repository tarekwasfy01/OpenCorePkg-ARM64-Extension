# Stage-1 address translation

The bounded walker translates one AArch64 EL1 stage-1 address through
ordinary 64-bit descriptors. It supports 4 KiB and 16 KiB granules, up
to 48-bit virtual and physical addresses, table permissions, access flags,
execute-never and WXN. It returns the leaf's remaining contiguous span and
the level at which a fault occurred.

`OcS1ConfigFromRegisters` accepts a restricted set of TCR_EL1, TTBR and
SCTLR_EL1 settings. It requires a 48-bit output address size and rejects
unsupported TCR features. The root must be granule-aligned. The caller must
also reject unsupported PSTATE and system features, including PAN, and
select the correct TTBR for each address.

`Arm64TcgRuntimeSetTranslation` enables the walker for instruction fetches
and the prototype's load/store blocks. Passing both regions as NULL restores
flat addressing. A span crossing a leaf boundary is rejected. Faults are
reported to the host runtime; architectural exception entry is not yet
implemented. The current runtime uses the scalar emitter, not the separate
TCG IR probe.

This implementation has no stage 2, TLB, tagged addresses, hardware AF/dirty
updates, memory attributes, concurrent table walks or permission indirection.
It cannot yet execute an unmodified macOS kernel.

Run the host and EFI tests from the repository root.

```sh
sh Arm64Runtime/Tcg/Mmu/Tests/run.sh
sh Arm64Runtime/Tcg/Tests/run-efi.sh
```

The EFI test maps guest code and data through page tables, executes guest
instructions, checks writes and verifies execute-never fault reporting.
The host test additionally exercises both granules, block mappings, upper
addresses, permissions, invalid descriptors and register configuration.

## Synchronous exceptions

The optional EL1 model in `../Exceptions/El1.c` handles A64 SVC and ERET
with EL0t, EL1t and EL1h stack banks. It records ESR, ELR and SPSR and
selects the synchronous vector. The runtime can also return an HVC exit
with its syndrome and next PC to a host dispatcher. The EFI test executes
an HVC and passes the syndrome to the existing host bridge.

This model does not provide a guest EL2, asynchronous interrupts, abort
vector entry, all PSTATE fields or system register instructions. HVC is
a host interception and the bridge dispatch is explicitly performed by
the caller. The test does not establish a macOS boot path.

The EL1 model also accepts a level-sensitive external IRQ at block
boundaries. It respects the IRQ mask and selects the corresponding vector.
The [virtual timer](../../Platform/Timer/README.md) can assert the IRQ.
