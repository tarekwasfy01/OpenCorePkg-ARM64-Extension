/*
 * Exercise the single-CPU GICv3 subset.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "GicV3.h"
#include <assert.h>
#include <stdio.h>

static void Write(OcMmioAccess access, OcGicV3 *g, uint64_t off, uint64_t v)
{
    assert(access(g, off, 4, 1, &v));
}
static uint64_t Cpu(OcGicV3 *g, uint32_t op, uint64_t value)
{
    int read;
    assert(OcGicCpuRegister(g, op, &value, &read));
    return value;
}
int main(void)
{
    OcGicV3 g;
    OcGicInit(&g);
    assert(!OcGicIrq(&g));
    Write(OcGicRedistributor, &g, 0x14, 0);
    Write(OcGicDistributor, &g, 0, 2);
    Write(OcGicRedistributor, &g, 0x10080, 1u << 27);
    Write(OcGicRedistributor, &g, 0x10100, 1u << 27);
    Cpu(&g, 0xd518cce0, 1);
    assert(OcGicSetLine(&g, 27, 1) && OcGicIrq(&g));
    assert(Cpu(&g, 0xd538cc00, 0) == 27 && !OcGicIrq(&g));
    Cpu(&g, 0xd518cc20, 27);
    assert(OcGicIrq(&g)); /* A level interrupt remains asserted. */
    assert(OcGicSetLine(&g, 27, 0) && !OcGicIrq(&g));
    assert(Cpu(&g, 0xd538cc00, 0) == 1023);
    Write(OcGicRedistributor, &g, 0x10200, 1u << 27);
    assert(OcGicIrq(&g));
    Cpu(&g, 0xd5184600, 0x80);
    assert(!OcGicIrq(&g));
    Write(OcGicRedistributor, &g, 0x10280, 1u << 27);
    Cpu(&g, 0xd5184600, 0xff);
    Write(OcGicRedistributor, &g, 0x10080, (1u << 27) | 2);
    Write(OcGicRedistributor, &g, 0x10100, 2);
    Cpu(&g, 0xd518cba0, (1u << 24) | 2);
    assert(!OcGicIrq(&g)); /* CPU 1 is absent. */
    Cpu(&g, 0xd518cba0, (1u << 24) | 1);
    assert(Cpu(&g, 0xd538cc00, 0) == 1);
    Cpu(&g, 0xd518cc20, 1);
    Write(OcGicDistributor, &g, 0x84, 1);
    Write(OcGicDistributor, &g, 0x104, 1);
    Write(OcGicDistributor, &g, 0x204, 1);
    uint64_t route = 1;
    assert(OcGicDistributor(&g, 0x6100, 8, 1, &route));
    assert(!OcGicIrq(&g));
    route = UINT64_C(1) << 31;
    assert(OcGicDistributor(&g, 0x6100, 8, 1, &route));
    assert(Cpu(&g, 0xd538cc00, 0) == 32);
    puts("PASS GICv3 enable, priority, acknowledge, EOI and level IRQ");
    return 0;
}
