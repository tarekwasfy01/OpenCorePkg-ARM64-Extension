/*
 * Ordinary AArch64 stage-1 table descriptors, 4K and 16K granules.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Stage1.h"

#define BIT(n) (UINT64_C(1) << (n))
#define PA_MASK (BIT(48) - 1)

static OcS1Status Finish(OcS1Result *r, OcS1Status status, unsigned level)
{
    r->status = status;
    r->level = level;
    return status;
}

OcS1Status OcS1ConfigFromRegisters(uint64_t tcr, uint64_t ttbr, uint64_t sctlr,
                                  unsigned upper, unsigned el0, OcS1Config *out)
{
    /* Only fields whose effects are handled or irrelevant to this walker
     * are accepted. Cacheability and ASIDs do not affect address lookup. */
    const uint64_t allowed = UINT64_C(0x0000ffff) |
        (UINT64_C(0xffff) << 16) | (UINT64_C(0x1f) << 32);
    if (!out || upper > 1 || el0 > 1 || !(sctlr & 1) ||
        (sctlr & BIT(25)) || (tcr & ~allowed) ||
        ((tcr >> 32) & 7) != 5 ||
        (tcr & BIT(upper ? 23 : 7)))
        return OcS1InvalidConfig;
    unsigned tg = (unsigned)((tcr >> (upper ? 30 : 14)) & 3);
    unsigned g;
    if (upper) {
        if (tg == 2) g = 12;
        else if (tg == 1) g = 14;
        else return OcS1InvalidConfig;
    } else {
        if (tg == 0) g = 12;
        else if (tg == 2) g = 14;
        else return OcS1InvalidConfig;
    }
    OcS1Config c;
    c.root = ttbr & PA_MASK & ~UINT64_C(1);
    c.granule_bits = g;
    c.va_bits = 64 - (unsigned)((tcr >> (upper ? 16 : 0)) & 63);
    c.upper = upper;
    c.el0 = el0;
    c.wxn = !!(sctlr & BIT(19));
    if (!OcS1ValidConfig(&c)) return OcS1InvalidConfig;
    *out = c;
    return OcS1Ok;
}

int OcS1ValidConfig(const OcS1Config *c)
{
    if (!c || (c->granule_bits != 12 && c->granule_bits != 14) ||
        c->va_bits < 25 || c->va_bits > 48 || c->upper > 1 ||
        c->el0 > 1 || c->wxn > 1)
        return 0;
    return !(c->root & (BIT(c->granule_bits) - 1)) && c->root <= PA_MASK;
}

OcS1Status OcS1Translate(const OcS1Config *c, uint64_t va, OcS1Access access,
                        OcS1Read64 read64, void *context, OcS1Result *r)
{
    if (!r) return OcS1InvalidConfig;
    r->physical = 0;
    r->contiguous = 0;
    if (!OcS1ValidConfig(c) || !read64 || (unsigned)access > OcS1Execute)
        return Finish(r, OcS1InvalidConfig, 0);

    unsigned g = c->granule_bits, stride = g - 3;
    uint64_t granule = BIT(g);
    uint64_t va_mask = BIT(c->va_bits) - 1;
    if ((!c->upper && (va & ~va_mask)) ||
        (c->upper && (va & ~va_mask) != ~va_mask))
        return Finish(r, OcS1Address, 0);

    unsigned levels = (c->va_bits - g + stride - 1) / stride;
    unsigned level = 4 - levels;
    uint64_t table = c->root;
    unsigned no_el0 = 0, read_only = 0, pxn = 0, uxn = 0;
    for (; level <= 3; level++) {
        unsigned shift = g + stride * (3 - level);
        unsigned bits = c->va_bits - shift;
        if (bits > stride) bits = stride;
        uint64_t index = (va >> shift) & (BIT(bits) - 1);
        uint64_t desc;
        if (index > (PA_MASK - table) / 8 ||
            !read64(context, table + index * 8, &desc))
            return Finish(r, OcS1Physical, level);
        if (!(desc & 1)) return Finish(r, OcS1Translation, level);
        /* Bits 49:48 are reserved in this descriptor format. */
        if (desc & (BIT(49) | BIT(48)))
            return Finish(r, OcS1Translation, level);

        if ((desc & 3) == 3 && level < 3) {
            no_el0 |= (unsigned)((desc >> 61) & 1);
            read_only |= (unsigned)((desc >> 62) & 1);
            pxn |= (unsigned)((desc >> 59) & 1);
            uxn |= (unsigned)((desc >> 60) & 1);
            table = desc & PA_MASK & ~(granule - 1);
            continue;
        }
        /* Level 3 requires a page descriptor. Level 0 never permits
         * a block. Without LPA2, 16K blocks are valid only at level 2. */
        if ((level == 3 && (desc & 3) != 3) ||
            (level < 3 && ((desc & 3) != 1 || level == 0 ||
                           (g == 14 && level != 2))))
            return Finish(r, OcS1Translation, level);
        uint64_t offset_mask = BIT(shift) - 1;
        if (desc & (offset_mask & ~(granule - 1)))
            return Finish(r, OcS1Translation, level);
        if (!(desc & BIT(10))) return Finish(r, OcS1AccessFlag, level);

        no_el0 |= !(desc & BIT(6));
        read_only |= !!(desc & BIT(7));
        pxn |= !!(desc & BIT(53));
        uxn |= !!(desc & BIT(54));
        if ((c->el0 && no_el0) || (access == OcS1Write && read_only) ||
            (access == OcS1Execute && ((c->el0 ? uxn : pxn) ||
                                      (c->wxn && !read_only))))
            return Finish(r, OcS1Permission, level);
        r->physical = (desc & PA_MASK & ~offset_mask) | (va & offset_mask);
        r->contiguous = (offset_mask + 1) - (va & offset_mask);
        return Finish(r, OcS1Ok, level);
    }
    return Finish(r, OcS1Translation, 3);
}
