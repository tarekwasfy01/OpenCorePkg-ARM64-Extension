/*
 * Synthetic page tables for the bounded stage-1 walker.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "../Stage1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned char Ram[0x40000];
static int Read64(void *unused, uint64_t address, uint64_t *value)
{
    (void)unused;
    if (address > sizeof(Ram) - 8) return 0;
    *value = 0;
    for (unsigned i = 0; i < 8; i++) *value |= (uint64_t)Ram[address + i] << (8 * i);
    return 1;
}
static void Write64(uint64_t address, uint64_t value)
{
    assert(address <= sizeof(Ram) - 8);
    for (unsigned i = 0; i < 8; i++) Ram[address + i] = value >> (8 * i);
}
static void TestGranule(unsigned g)
{
    unsigned stride = g - 3;
    uint64_t page = UINT64_C(1) << g;
    uint64_t va = 0x12345678, pa = 0x30000;
    uint64_t leaf = 0;
    OcS1Config c = { page, g, 48, 0, 0, 0 };
    OcS1Result r;
    memset(Ram, 0, sizeof(Ram));
    for (unsigned level = 0; level < 4; level++) {
        unsigned shift = g + stride * (3 - level);
        unsigned bits = 48 - shift;
        if (bits > stride) bits = stride;
        uint64_t index = (va >> shift) & ((UINT64_C(1) << bits) - 1);
        uint64_t slot = page * (level + 1) + index * 8;
        if (level < 3) Write64(slot, page * (level + 2) | 3);
        else { leaf = slot; Write64(slot, pa | 3 | (1 << 10) | (1 << 6)); }
    }
    assert(OcS1Translate(&c, va, OcS1Read, Read64, NULL, &r) == OcS1Ok);
    assert(r.level == 3 && r.physical == pa + (va & (page - 1)));
    assert(r.contiguous == page - (va & (page - 1)));
    c.el0 = 1;
    assert(OcS1Translate(&c, va, OcS1Write, Read64, NULL, &r) == OcS1Ok);
    Write64(leaf, pa | 3 | (1 << 10) | (1 << 6) | (1 << 7));
    assert(OcS1Translate(&c, va, OcS1Write, Read64, NULL, &r) == OcS1Permission);
    Write64(leaf, pa | 3 | (1 << 10) | (1 << 6) | (UINT64_C(1) << 54));
    assert(OcS1Translate(&c, va, OcS1Execute, Read64, NULL, &r) == OcS1Permission);
    c.el0 = 0;
    assert(OcS1Translate(&c, va, OcS1Execute, Read64, NULL, &r) == OcS1Ok);
    c.wxn = 1;
    assert(OcS1Translate(&c, va, OcS1Execute, Read64, NULL, &r) == OcS1Permission);
    c.wxn = 0;
    Write64(leaf, pa | 3);
    assert(OcS1Translate(&c, va, OcS1Read, Read64, NULL, &r) == OcS1AccessFlag);
    Write64(leaf, 0);
    assert(OcS1Translate(&c, va, OcS1Read, Read64, NULL, &r) == OcS1Translation);
    Write64(leaf, pa | 3 | (1 << 10) | (1 << 6));
    uint64_t top = page + ((va >> (g + stride * 3)) &
                    ((UINT64_C(1) << (48 - g - stride * 3)) - 1)) * 8;
    Write64(top, 2 * page | 3 | (UINT64_C(1) << 61) | (UINT64_C(1) << 62));
    c.el0 = 1;
    assert(OcS1Translate(&c, va, OcS1Read, Read64, NULL, &r) == OcS1Permission);
    c.el0 = 0;
    assert(OcS1Translate(&c, va, OcS1Write, Read64, NULL, &r) == OcS1Permission);
    c.upper = 1;
    uint64_t upper = va | UINT64_C(0xffff000000000000);
    assert(OcS1Translate(&c, upper, OcS1Read, Read64, NULL, &r) == OcS1Ok);
    assert(OcS1Translate(&c, va, OcS1Read, Read64, NULL, &r) == OcS1Address);
    c.upper = 0;
    Write64(top, sizeof(Ram) | 3);
    assert(OcS1Translate(&c, va, OcS1Read, Read64, NULL, &r) == OcS1Physical);
    c.root++;
    assert(OcS1Translate(&c, va, OcS1Read, Read64, NULL, &r) == OcS1InvalidConfig);
}
static void TestBlock(void)
{
    OcS1Config c = { 0x1000, 12, 39, 0, 0, 0 };
    OcS1Result r;
    memset(Ram, 0, sizeof(Ram));
    Write64(0x1000, 0x2000 | 3);
    Write64(0x2000 + 8, UINT64_C(0x400000) | 1 | (1 << 10));
    assert(OcS1Translate(&c, 0x201234, OcS1Read, Read64, NULL, &r) == OcS1Ok);
    assert(r.level == 2 && r.physical == 0x401234 && r.contiguous == 0x1fedcc);
    Write64(0x2000 + 8, UINT64_C(0x401000) | 1 | (1 << 10));
    assert(OcS1Translate(&c, 0x201234, OcS1Read, Read64, NULL, &r) == OcS1Translation);
}
static void TestRegisters(void)
{
    OcS1Config c;
    uint64_t tcr = 16 | (UINT64_C(16) << 16) | (UINT64_C(2) << 30) |
                   (UINT64_C(5) << 32);
    assert(OcS1ConfigFromRegisters(tcr, 0x1234000000002000ULL, 1, 0, 0, &c) == OcS1Ok);
    assert(c.root == 0x2000 && c.granule_bits == 12 && c.va_bits == 48);
    assert(OcS1ConfigFromRegisters(tcr, 0x4000, 1, 1, 1, &c) == OcS1Ok);
    assert(c.upper == 1 && c.el0 == 1);
    tcr = (tcr & ~(UINT64_C(3) << 14)) | (UINT64_C(2) << 14);
    assert(OcS1ConfigFromRegisters(tcr, 0x4000, 1 | (1 << 19), 0, 0, &c) == OcS1Ok);
    assert(c.granule_bits == 14 && c.wxn == 1);
    assert(OcS1ConfigFromRegisters(tcr | (UINT64_C(1) << 37), 0x4000, 1, 0, 0, &c) == OcS1InvalidConfig);
    assert(OcS1ConfigFromRegisters(tcr | (1 << 7), 0x4000, 1, 0, 0, &c) == OcS1InvalidConfig);
    assert(OcS1ConfigFromRegisters(tcr, 0x1000, 1, 0, 0, &c) == OcS1InvalidConfig);
    assert(OcS1ConfigFromRegisters(tcr, 0x4000, 0, 0, 0, &c) == OcS1InvalidConfig);
}
int main(void)
{
    TestRegisters();
    TestGranule(12);
    TestGranule(14);
    TestBlock();
    puts("PASS stage-1 4K/16K tables, blocks, permissions and faults");
    return 0;
}
