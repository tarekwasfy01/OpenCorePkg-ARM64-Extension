# EL1 system registers

The runtime can enable a restricted EL1 register model with
`Arm64TcgRuntimeSetSystem` after enabling the EL1 exception model.
It handles MRS/MSR for SCTLR, TCR, TTBR0/1, VBAR, ELR, SPSR, ESR and FAR.
Writes that enable or change stage-1 translation are validated before
the new state is committed. A rejected write leaves the guest PC and
register state unchanged and returns an unsupported-instruction exit.

The supported page-table formats and restrictions are documented in
[the stage-1 notes](../Mmu/README.md). System-register accesses currently
require EL1t or EL1h. The model omits architectural barriers, TLB
maintenance, feature discovery, other system registers and EL0 access
controls. It is not a complete privileged CPU.

The OVMF runtime test programs TCR and SCTLR using guest instructions,
fetches through the resulting page tables, reads SCTLR and disables
translation again. Run `sh Arm64Runtime/Tcg/Tests/run-efi.sh` from the
repository root, or use the QEMU library options in the
[TCG test instructions](../Qemu/Port/README.md).
