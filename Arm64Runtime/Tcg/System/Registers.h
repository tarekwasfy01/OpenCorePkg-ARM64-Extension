/*
 * Restricted EL1 system-register interface.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_EL1_REGISTERS_H
#define OC_EL1_REGISTERS_H
#include <stdint.h>
#include "../Exceptions/El1.h"

typedef struct {
    uint64_t sctlr, tcr, ttbr0, ttbr1, cpacr, mair;
} OcEl1Registers;

/* Access known EL1 registers. The caller validates translation changes
 * before committing a write to the live CPU. */
int OcEl1RegisterAccess(OcEl1Registers *regs, OcEl1State *exception,
                        uint32_t instruction, uint64_t *value, int *is_read);
#endif
