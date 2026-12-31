/*
 * GICv3 single-CPU Group 1 subset. Unsupported registers read as zero.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "GicV3.h"

void OcGicInit(OcGicV3 *g)
{
    if (!g) return;
    volatile uint8_t *bytes = (volatile uint8_t *)g;
    for (size_t i = 0; i < sizeof(*g); i++) bytes[i] = 0;
    g->pmr = 0xff;
    for (unsigned i = 0; i < OC_GIC_IRQS; i++) g->priority[i] = 0xa0;
}

int OcGicSetLine(OcGicV3 *g, unsigned id, int asserted)
{
    if (!g || id < 16 || id >= OC_GIC_IRQS) return 0;
    g->level[id] = !!asserted;
    return 1;
}

static unsigned Best(const OcGicV3 *g)
{
    unsigned best = 1023, priority = g->pmr, running = 256;
    if (!g->distributor_enabled || !g->cpu_enabled || !g->awake) return best;
    for (unsigned i = 0; i < OC_GIC_IRQS; i++)
        if (g->active[i] && g->priority[i] < running) running = g->priority[i];
    for (unsigned i = 0; i < OC_GIC_IRQS; i++) {
        if (g->enabled[i] && g->group[i] && !g->active[i] &&
            (i < 32 || (g->route[i] & UINT64_C(0xff00ffffff)) == 0 ||
             (g->route[i] & (UINT64_C(1) << 31))) &&
            (g->pending[i] || g->level[i]) && g->priority[i] < priority &&
            g->priority[i] < running) {
            best = i;
            priority = g->priority[i];
        }
    }
    return best;
}

int OcGicIrq(const OcGicV3 *g) { return g && Best(g) != 1023; }

static int Bitmap(OcGicV3 *g, unsigned first, unsigned kind, int write, uint64_t *value)
{
    uint64_t result = 0, v = *value;
    if (first >= OC_GIC_IRQS) return 0;
    for (unsigned bit = 0; bit < 32 && first + bit < OC_GIC_IRQS; bit++) {
        unsigned id = first + bit;
        uint8_t *field = kind == 0 ? &g->group[id] :
                         kind <= 2 ? &g->enabled[id] :
                         kind <= 4 ? &g->pending[id] : &g->active[id];
        if (!write) result |= (uint64_t)!!*field << bit;
        else if (kind == 0) *field = (v >> bit) & 1;
        else if ((v >> bit) & 1) *field = (kind & 1) ? 1 : 0;
    }
    if (!write) *value = result;
    return 1;
}

static int Registers(OcGicV3 *g, uint64_t off, unsigned size, int write,
                     uint64_t *value, unsigned first, unsigned limit)
{
    if (off >= 0x80 && off < 0x400 && size == 4 && !(off & 3)) {
        unsigned kind, word;
        if (off >= 0x80 && off < 0x100) { kind = 0; word = (off - 0x80) / 4; }
        else if (off >= 0x100 && off < 0x180) { kind = 1; word = (off - 0x100) / 4; }
        else if (off >= 0x180 && off < 0x200) { kind = 2; word = (off - 0x180) / 4; }
        else if (off >= 0x200 && off < 0x280) { kind = 3; word = (off - 0x200) / 4; }
        else if (off >= 0x280 && off < 0x300) { kind = 4; word = (off - 0x280) / 4; }
        else if (off >= 0x300 && off < 0x380) { kind = 5; word = (off - 0x300) / 4; }
        else if (off >= 0x380 && off < 0x400) { kind = 6; word = (off - 0x380) / 4; }
        else return 0;
        unsigned id = first + word * 32;
        if (id >= limit) { if (!write) *value = 0; return 1; }
        return Bitmap(g, id, kind, write, value);
    }
    if (off >= 0x400 && off < 0x400 + limit - first &&
        (size == 1 || size == 2 || size == 4) && size <= 0x400 + limit - first - off) {
        unsigned id = first + (unsigned)(off - 0x400);
        uint64_t result = 0;
        for (unsigned i = 0; i < size; i++) {
            if (write) g->priority[id+i] = (uint8_t)(*value >> (i*8));
            else result |= (uint64_t)g->priority[id+i] << (i*8);
        }
        if (!write) *value = result;
        return 1;
    }
    /* Interrupt configuration reads report level-sensitive interrupts. */
    if (off >= 0xc00 && off < 0xd00 && size == 4) {
        if (!write) *value = 0;
        return 1;
    }
    return 0;
}

int OcGicDistributor(void *context, uint64_t off, unsigned size, int write, uint64_t *value)
{
    OcGicV3 *g = context;
    if (!g || !value) return 0;
    if (off == 0 && size == 4) {
        if (write) g->distributor_enabled = !!(*value & 2);
        else *value = 0x50 | (g->distributor_enabled ? 2 : 0);
        return 1;
    }
    if (off == 4 && size == 4 && !write) { *value = 3 | (15u << 19); return 1; }
    if (off == 0xffe8 && size == 4 && !write) { *value = 0x30; return 1; }
    if (off >= 0x6000 + 32*8 && off < 0x6000 + OC_GIC_IRQS*8 &&
        ((size == 8 && !(off & 7)) || (size == 4 && !(off & 3)))) {
        unsigned id = (unsigned)((off - 0x6000) / 8);
        unsigned shift = (unsigned)(off & 4) * 8;
        uint64_t mask = UINT64_C(0xff80ffffff);
        if (write) {
            uint64_t part = size == 8 ? *value :
                ((g->route[id] & ~(UINT64_C(0xffffffff) << shift)) |
                 ((*value & UINT64_C(0xffffffff)) << shift));
            g->route[id] = part & mask;
        } else {
            *value = size == 8 ? g->route[id] :
                     (g->route[id] >> shift) & UINT64_C(0xffffffff);
        }
        return 1;
    }
    if (off >= 0x80 && off < 0x100 && size == 4 && off == 0x80) {
        if (!write) *value = 0; /* SGI/PPI group belongs to redistributor. */
        return 1;
    }
    if (off >= 0x80 && off < 0x800) {
        /* Distributor registers use global interrupt numbering. */
        unsigned bank = (unsigned)((off & 0x7f) / 4);
        if (off < 0x400 && bank == 0 && size == 4) { if (!write) *value = 0; return 1; }
    }
    if (off >= 0x400 && off < 0x420) { if (!write) *value = 0; return 1; }
    return Registers(g, off, size, write, value, 0, OC_GIC_IRQS);
}

int OcGicRedistributor(void *context, uint64_t off, unsigned size, int write, uint64_t *value)
{
    OcGicV3 *g = context;
    if (!g || !value) return 0;
    if (off == 8 && size == 8 && !write) { *value = 1u << 4; return 1; }
    if (off == 0 && size == 4) { if (!write) *value = 0; return 1; }
    if (off == 0x14 && size == 4) {
        if (write) g->awake = !(*value & 2);
        else *value = g->awake ? 0 : 6;
        return 1;
    }
    if (off == 0xffe8 && size == 4 && !write) { *value = 0x30; return 1; }
    if (off >= 0x10000) return Registers(g, off - 0x10000, size, write, value, 0, 32);
    return 0;
}

int OcGicCpuRegister(OcGicV3 *g, uint32_t insn, uint64_t *value, int *read)
{
    if (!g || !value || !read) return 0;
    uint32_t op = insn & UINT32_C(0xffffffe0);
    int r = !!(op & UINT32_C(0x00200000));
    uint32_t key = op & ~UINT32_C(0x00200000);
    uint64_t v = *value;
    switch (key) {
    case 0xd518cc00: /* ICC_IAR1_EL1 */
        if (!r) return 0;
        v = Best(g);
        if (v != 1023) { g->pending[v] = 0; g->active[v] = 1; }
        break;
    case 0xd518cba0: { /* ICC_SGI1R_EL1, target affinity zero only */
        if (r) return 0;
        unsigned id = (unsigned)((v >> 24) & 15);
        uint64_t affinity = (v >> 16) & 0xff;
        affinity |= ((v >> 32) & 0xff) << 8;
        affinity |= ((v >> 48) & 0xff) << 16;
        if ((v & (UINT64_C(1) << 40)) ||
            (!affinity && !((v >> 44) & 15) && (v & 1))) g->pending[id] = 1;
        break;
    }
    case 0xd518cc20: /* ICC_EOIR1_EL1, combined priority drop/deactivation */
        if (r) return 0;
        if ((v & 0xffffff) < OC_GIC_IRQS) g->active[v & 0xffffff] = 0;
        break;
    case 0xd5184600: if (r) v = g->pmr; else g->pmr = (uint8_t)v; break;
    case 0xd518cce0: if (r) v = g->cpu_enabled; else g->cpu_enabled = !!(v & 1); break;
    case 0xd518cca0: if (r) v = 7; break; /* SRE always enabled */
    case 0xd518cc80: if (!r) return 0; v = 0; break; /* CTLR, combined EOI */
    case 0xd518cb60: /* RPR */
        if (!r) return 0;
        v = 0xff;
        for (unsigned i = 0; i < OC_GIC_IRQS; i++)
            if (g->active[i] && g->priority[i] < v) v = g->priority[i];
        break;
    default: return 0;
    }
    *read = r;
    if (r) *value = v;
    return 1;
}
