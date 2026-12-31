/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "Smccc.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    uint64_t x = 0xc1000000;
    assert(OcVmappleSmccc(0, &x) && x == UINT64_MAX);
    x = 0xc10000ff;
    assert(OcVmappleSmccc(0, &x) && x == UINT64_MAX);
    x = 0xc1000100;
    assert(!OcVmappleSmccc(0, &x) && x == 0xc1000100);
    x = 0xc1000001;
    assert(!OcVmappleSmccc(1, &x) && x == 0xc1000001);
    x = UINT64_C(0x1c1000001);
    assert(!OcVmappleSmccc(0, &x));
    assert(!OcVmappleSmccc(0, 0));
    puts("PASS VMApple SMCCC filtering");
}
