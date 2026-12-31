/*
 * Restricted AArch64 EL1 synchronous exception state.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_ARM64_EL1_H
#define OC_ARM64_EL1_H
#include <stdint.h>

typedef struct {
    uint64_t vbar, elr, spsr, esr, far, sp_el0, sp_el1;
} OcEl1State;

typedef struct {
    uint64_t sp, pc, pstate;
} OcEl1Frame;

/* Handles SVC and ERET for AArch64 EL0/EL1. Returns 1 when handled,
 * 0 for an unsupported instruction or execution state. The caller must
 * supply the address of the instruction in frame->pc. */
/* Deliver a level-sensitive IRQ if unmasked. Returns 1 on entry, 0
 * when masked or when the state cannot be represented. */
int OcEl1Irq(OcEl1State *state, OcEl1Frame *frame);
int OcEl1Step(OcEl1State *state, OcEl1Frame *frame, uint32_t instruction);
#endif
