/*
 * Synchronous SVC entry and ERET for a restricted AArch64 EL1 model.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "El1.h"

#define MODE_MASK UINT64_C(0xf)
#define DAIF_MASK UINT64_C(0x3c0)
#define IL_BIT (UINT64_C(1) << 25)
#define SUPPORTED_PSTATE (UINT64_C(0xf0000000) | DAIF_MASK | MODE_MASK)

static int ModeValid(uint64_t mode)
{
    return mode == 0 || mode == 4 || mode == 5;
}

int OcEl1Irq(OcEl1State *s, OcEl1Frame *f)
{
    if (!s || !f || (s->vbar & 0x7ff)) return 0;
    uint64_t mode = f->pstate & MODE_MASK;
    if (!ModeValid(mode) || (f->pstate & ~SUPPORTED_PSTATE) ||
        (f->pstate & (UINT64_C(1) << 7))) return 0;
    uint64_t vector = mode == 0 ? 0x480 : mode == 4 ? 0x80 : 0x280;
    if (mode == 5) s->sp_el1 = f->sp;
    else s->sp_el0 = f->sp;
    s->elr = f->pc; /* IRQ is taken before the next instruction. */
    s->spsr = f->pstate;
    f->sp = s->sp_el1;
    f->pc = s->vbar + vector;
    f->pstate = (f->pstate & ~MODE_MASK) | DAIF_MASK | 5;
    return 1;
}

int OcEl1Step(OcEl1State *s, OcEl1Frame *f, uint32_t insn)
{
    if (!s || !f) return 0;
    uint64_t mode = f->pstate & MODE_MASK;
    if (!ModeValid(mode) || (f->pstate & ~SUPPORTED_PSTATE)) return 0;

    /* SVC #imm16. The preferred return address is the next instruction. */
    if ((insn & UINT32_C(0xffe0001f)) == UINT32_C(0xd4000001)) {
        if (s->vbar & 0x7ff) return 0;
        uint64_t vector = mode == 0 ? 0x400 : mode == 4 ? 0 : 0x200;
        if (mode == 5) s->sp_el1 = f->sp;
        else s->sp_el0 = f->sp; /* EL1t and EL0t use SP_EL0. */
        s->elr = f->pc + 4;
        s->spsr = f->pstate;
        s->esr = (UINT64_C(0x15) << 26) | IL_BIT | ((insn >> 5) & 0xffff);
        f->sp = s->sp_el1;
        f->pc = s->vbar + vector;
        f->pstate = (f->pstate & ~MODE_MASK) | DAIF_MASK | 5;
        return 1;
    }

    /* ERET is privileged. Reject unsupported return modes without changing
     * state; a complete CPU must implement illegal-return handling. */
    if (insn == UINT32_C(0xd69f03e0) && mode != 0) {
        uint64_t target = s->spsr & MODE_MASK;
        if (!ModeValid(target) || (s->spsr & ~SUPPORTED_PSTATE)) return 0;
        if (mode == 5) s->sp_el1 = f->sp;
        else s->sp_el0 = f->sp;
        f->sp = target == 5 ? s->sp_el1 : s->sp_el0;
        f->pc = s->elr;
        f->pstate = s->spsr;
        return 1;
    }
    return 0;
}
