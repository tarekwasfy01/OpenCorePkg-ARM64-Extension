/*
 * Decode MRS/MSR for the EL1 registers supported by the runtime.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Registers.h"

int OcEl1RegisterAccess(OcEl1Registers *r, OcEl1State *e,
                        uint32_t instruction, uint64_t *value, int *is_read)
{
    if (!r || !e || !value || !is_read) return 0;
    uint32_t op = instruction & UINT32_C(0xffffffe0);
    int read = !!(op & UINT32_C(0x00200000));
    uint32_t write_op = op & ~UINT32_C(0x00200000);
    uint64_t *reg;
    /* Advertise only the implemented stage-one granules and PA width.
       This model has no 64K granule or stage-two translation. */
    if (op == UINT32_C(0xd5380700)) {
        *is_read = 1;
        *value = UINT64_C(5) | (UINT64_C(1) << 20) | (UINT64_C(15) << 24);
        return 1;
    }
    switch (write_op) {
    case 0xd5181000: reg = &r->sctlr; break;
    case 0xd5181040: reg = &r->cpacr; break;
    case 0xd518a200: reg = &r->mair; break;
    case 0xd5182040: reg = &r->tcr; break;
    case 0xd5182000: reg = &r->ttbr0; break;
    case 0xd5182020: reg = &r->ttbr1; break;
    case 0xd518c000: reg = &e->vbar; break;
    case 0xd5184020: reg = &e->elr; break;
    case 0xd5184000: reg = &e->spsr; break;
    case 0xd5185200: reg = &e->esr; break;
    case 0xd5186000: reg = &e->far; break;
    default: return 0;
    }
    *is_read = read;
    if (read) *value = *reg;
    else *reg = *value;
    return 1;
}
