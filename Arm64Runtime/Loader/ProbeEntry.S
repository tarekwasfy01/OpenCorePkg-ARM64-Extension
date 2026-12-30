// ARM64 EFI-shaped PE fixture. X0 is a guest RAM offset in this test ABI.
// SPDX-License-Identifier: GPL-2.0-or-later
.text
.globl ProbeEntry
ProbeEntry:
    movz x1, #42
    str x1, [x0, #8]
    ldr x2, [x0, #8]
    add x3, x2, #1
    ret
