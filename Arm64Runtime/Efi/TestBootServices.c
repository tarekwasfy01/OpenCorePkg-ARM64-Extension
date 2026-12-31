/* Host tests for the EFI memory and boot-services adapter.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "BootServices.h"
#include "Bytes.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    OcEfiMemory m;
    assert(!OcEfiMemoryInit(&m, 1, 1));
    assert(!OcEfiMemoryInit(&m, 4096, UINT64_MAX));
    assert(OcEfiMemoryInit(&m, 0x10000, 16));
    uint64_t address = 0, key = 0;
    size_t bytes = 0;
    assert(OcEfiMemoryMap(&m, NULL, &bytes, &key) == OC_EFI_BUFFER_TOO_SMALL);
    assert(bytes == 40);
    assert(!OcEfiAllocate(&m, 0, 2, 4, &address, 0) && address == 0x10000);
    uint64_t fixed = 0x18000;
    assert(!OcEfiAllocate(&m, 2, 4, 2, &fixed, 0) && fixed == 0x18000);
    uint64_t max = 0x1bfff;
    assert(!OcEfiAllocate(&m, 1, 3, 1, &max, 0) && max == 0x1b000);
    assert(!OcEfiFree(&m, 0x11000, 2, 0));
    assert(OcEfiFree(&m, 0x11000, 1, 0) == OC_EFI_NOT_FOUND);
    uint8_t map[1024];
    bytes = sizeof(map);
    assert(!OcEfiMemoryMap(&m, map, &bytes, &key));
    assert(bytes == 8*40 && EfiGet(map, 4) == 2 && EfiGet(map+8, 8) == 0x10000);
    assert(OcEfiExitBootServices(&m, key-1) == OC_EFI_INVALID);
    assert(!OcEfiExitBootServices(&m, key));
    assert(OcEfiAllocate(&m, 0, 2, 1, &address, 0) == OC_EFI_INVALID);

    uint64_t *ram = calloc(1, 0x20000);
    assert(ram);
    OcEfiConsole c;
    OcEfiBoot b;
    assert(OcEfiConsoleInit(&c, ram, 0x20000, 0x100, 0x200, 0x300));
    assert(OcEfiMemoryInit(&m, 0x10000, 16));
    assert(!OcEfiBootInit(&b, &c, &m, 0x100, 0x800, 1));
    assert(OcEfiBootInit(&b, &c, &m, 0x400, 0x800, 1));
    uint8_t *p = (uint8_t *)ram;
    assert(EfiGet(p+0x100+96, 8) == 0x400);
    assert(EfiGet(p+0x400+40, 8) == 0x800);
    uint64_t regs[5] = { 2, 4097, 0x900, 0, 0 };
    uint64_t esr = (UINT64_C(0x16) << 26) | OC_EFI_BOOT_HVC;
    assert(!OcEfiBootDispatch(&b, 0x805, esr, regs));
    assert(!OcEfiBootDispatch(&b, 0x804, esr ^ 1, regs));
    assert(OcEfiBootDispatch(&b, 0x81c, esr, regs) && !regs[0]);
    assert(EfiGet(p+0x900, 8) == 0x10000);
    regs[0]=0x10000;
    assert(OcEfiBootDispatch(&b, 0x824, esr, regs) && !regs[0]);
    regs[0]=2; regs[1]=17; regs[2]=0x900;
    assert(OcEfiBootDispatch(&b, 0x81c, esr, regs) && !regs[0]);
    regs[0]=EfiGet(p+0x900, 8);
    assert(OcEfiBootDispatch(&b, 0x824, esr, regs) && !regs[0]);
    EfiPut(p+0x910, 0, 8);
    regs[0]=0x910; regs[1]=0; regs[2]=0x920; regs[3]=0x930; regs[4]=0x940;
    assert(OcEfiBootDispatch(&b, 0x814, esr, regs) && regs[0] == OC_EFI_BUFFER_TOO_SMALL);
    assert(EfiGet(p+0x910, 8) == 40 && EfiGet(p+0x930, 8) == 40 && EfiGet(p+0x940, 4) == 1);
    EfiPut(p+0x910, 1024, 8);
    regs[0]=0x910; regs[1]=0xa00;
    assert(OcEfiBootDispatch(&b, 0x814, esr, regs) && !regs[0]);
    assert(OcEfiBootLoadedImage(&b, 0x1100, 0x2000, 0x3000, 0x1200, 4));
    const uint8_t loaded_guid[16] = {0xa1,0x31,0x1b,0x5b,0x62,0x95,0xd2,0x11,
                                      0x8e,0x3f,0x00,0xa0,0xc9,0x69,0x72,0x3b};
    for (unsigned i=0; i<16; ++i) p[0xb00+i] = loaded_guid[i];
    regs[0]=1; regs[1]=0xb00; regs[2]=0xb20;
    assert(OcEfiBootDispatch(&b, 0x83c, esr, regs) && !regs[0]);
    assert(EfiGet(p+0xb20, 8) == 0x1100 && EfiGet(p+0x1100+56, 8) == 0x1200);
    regs[0]=1; regs[1]=EfiGet(p+0x920, 8);
    assert(OcEfiBootDispatch(&b, 0x82c, esr, regs) && !regs[0] && m.exited);
    regs[0]=2; regs[1]=1; regs[2]=0x900;
    assert(OcEfiBootDispatch(&b, 0x81c, esr, regs) && regs[0] == OC_EFI_UNSUPPORTED);
    const uint64_t base = UINT64_C(0x100000000);
    assert(OcEfiConsoleInitAt(&c, ram, 0x20000, base, base+0x100, base+0x200, base+0x300));
    assert(!OcEfiGuestSpan(&c, base-1, 1));
    assert(!OcEfiGuestSpan(&c, base+0x20000, 1));
    assert(OcEfiMemoryInit(&m, base+0x10000, 16));
    assert(OcEfiBootInit(&b, &c, &m, base+0x400, base+0x800, base+1));
    regs[0]=2; regs[1]=4096; regs[2]=base+0x900;
    assert(OcEfiBootDispatch(&b, base+0x81c, esr, regs) && !regs[0]);
    assert(EfiGet(p+0x900, 8) == base+0x10000);
    free(ram);
    puts("PASS EFI allocation, map, dispatch and ExitBootServices");
}
