/*
 * EFI memory services reached through guest HVC trampolines.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "BootServices.h"
#include "Bytes.h"

static int Overlap(uint64_t a, uint64_t n, uint64_t b, uint64_t m)
{
    return a < b + m && b < a + n;
}
static int Pointer(const OcEfiConsole *c, uint64_t p, unsigned n, unsigned align)
{
    return p && !(p & (align-1)) && OcEfiGuestSpan(c, p, n) != NULL;
}
int OcEfiBootInit(OcEfiBoot *b, OcEfiConsole *c, OcEfiMemory *m,
                   uint64_t table, uint64_t stubs, uint64_t image)
{
    if (!b || !c || !c->ram || !m || !image || (table & 7) || (stubs & 3) ||
        !OcEfiGuestSpan(c, table, OC_EFI_BOOT_TABLE_SIZE) ||
        !OcEfiGuestSpan(c, stubs, OC_EFI_BOOT_STUB_BYTES) ||
        !m->pages || m->pages > UINT64_MAX / OC_EFI_PAGE_SIZE ||
        m->pages * OC_EFI_PAGE_SIZE > SIZE_MAX ||
        !OcEfiGuestSpan(c, m->base, (size_t)(m->pages * OC_EFI_PAGE_SIZE))) return 0;
    uint64_t starts[] = { c->system_table, c->text_output, c->trampoline,
                          table, stubs, m->base };
    uint64_t lengths[] = { OC_EFI_SYSTEM_TABLE_SIZE, OC_EFI_TEXT_OUTPUT_SIZE, 8,
                           OC_EFI_BOOT_TABLE_SIZE, OC_EFI_BOOT_STUB_BYTES,
                           m->pages * OC_EFI_PAGE_SIZE };
    for (unsigned i = 0; i < 6; ++i)
        for (unsigned j = i+1; j < 6; ++j)
            if (Overlap(starts[i], lengths[i], starts[j], lengths[j])) return 0;
    uint8_t *p = OcEfiGuestSpan(c, table, OC_EFI_BOOT_TABLE_SIZE);
    for (unsigned i = 0; i < OC_EFI_BOOT_TABLE_SIZE; ++i) p[i] = 0;
    EfiPut(p, UINT64_C(0x56524553544f4f42), 8); /* BOOTSERV */
    EfiPut(p+8, 0x0002001f, 4); EfiPut(p+12, OC_EFI_BOOT_TABLE_SIZE, 4);
    /* Stub 0..5 implement the six services. Stub 6 reports unsupported. */
    const unsigned offsets[] = { 40, 48, 56, 64, 72, 232 };
    for (unsigned i = 0; i < 44; ++i) EfiPut(p+24+i*8, stubs+6*8, 8);
    EfiPut(p+160, 0, 8); /* Reserved */
    for (unsigned i = 0; i < 6; ++i) EfiPut(p+offsets[i], stubs+i*8, 8);
    for (unsigned i = 0; i < OC_EFI_BOOT_STUB_COUNT; ++i) {
        uint8_t *stub = OcEfiGuestSpan(c, stubs + i*8, 8);
        EfiPut(stub, UINT32_C(0xd4000002) | ((uint32_t)OC_EFI_BOOT_HVC << 5), 4);
        EfiPut(stub+4, UINT32_C(0xd65f03c0), 4);
    }
    EfiUpdateTableCrc(p, OC_EFI_BOOT_TABLE_SIZE);
    EfiPut(OcEfiGuestSpan(c, c->system_table, OC_EFI_SYSTEM_TABLE_SIZE)+96, table, 8);
    EfiUpdateTableCrc(OcEfiGuestSpan(c, c->system_table, OC_EFI_SYSTEM_TABLE_SIZE), OC_EFI_SYSTEM_TABLE_SIZE);
    b->console = c; b->memory = m; b->table = table; b->stubs = stubs; b->image_handle = image;
    return 1;
}
static uint64_t AllocatePages(OcEfiBoot *b, uint64_t *r)
{
    OcEfiConsole *c = b->console;
    if (r[0] > 2 || r[1] > UINT32_MAX || !Pointer(c, r[3], 8, 8)) return OC_EFI_INVALID;
    uint64_t address = EfiGet(OcEfiGuestSpan(c, r[3], 8), 8);
    uint64_t status = OcEfiAllocate(b->memory, (unsigned)r[0], (uint32_t)r[1], r[2], &address, 0);
    if (!status) EfiPut(OcEfiGuestSpan(c, r[3], 8), address, 8);
    return status;
}
static uint64_t AllocatePool(OcEfiBoot *b, uint64_t *r)
{
    OcEfiConsole *c = b->console;
    if (r[0] > UINT32_MAX || !Pointer(c, r[2], 8, 8)) return OC_EFI_INVALID;
    uint64_t pages = r[1] ? 1 + (r[1]-1) / OC_EFI_PAGE_SIZE : 1, address = 0;
    uint64_t status = OcEfiAllocate(b->memory, 0, (uint32_t)r[0], pages, &address, 1);
    if (!status) EfiPut(OcEfiGuestSpan(c, r[2], 8), address, 8);
    return status;
}
static uint64_t GetMemoryMap(OcEfiBoot *b, uint64_t *r)
{
    OcEfiConsole *c = b->console;
    if (!Pointer(c, r[0], 8, 8) || !Pointer(c, r[2], 8, 8) ||
        !Pointer(c, r[3], 8, 8) || !Pointer(c, r[4], 4, 4)) return OC_EFI_INVALID;
    size_t bytes = 0;
    uint64_t key = 0, status = OcEfiMemoryMap(b->memory, NULL, &bytes, &key);
    if (status != OC_EFI_BUFFER_TOO_SMALL) return status;
    uint64_t capacity = EfiGet(OcEfiGuestSpan(c, r[0], 8), 8);
    if (!r[1] || capacity < bytes) {
        EfiPut(OcEfiGuestSpan(c, r[0], 8), bytes, 8);
        EfiPut(OcEfiGuestSpan(c, r[3], 8), OC_EFI_DESCRIPTOR_SIZE, 8);
        EfiPut(OcEfiGuestSpan(c, r[4], 8), 1, 4);
        return OC_EFI_BUFFER_TOO_SMALL;
    }
    if (!Pointer(c, r[1], (unsigned)bytes, 8)) return OC_EFI_INVALID;
    status = OcEfiMemoryMap(b->memory, OcEfiGuestSpan(c, r[1], bytes), &bytes, &key);
    if (!status) {
        EfiPut(OcEfiGuestSpan(c, r[0], 8), bytes, 8); EfiPut(OcEfiGuestSpan(c, r[2], 8), key, 8);
        EfiPut(OcEfiGuestSpan(c, r[3], 8), OC_EFI_DESCRIPTOR_SIZE, 8); EfiPut(OcEfiGuestSpan(c, r[4], 8), 1, 4);
    }
    return status;
}
int OcEfiBootDispatch(OcEfiBoot *b, uint64_t pc, uint64_t esr, uint64_t r[5])
{
    if (!b || !b->console || !b->memory || !r || pc < 4 ||
        ((esr >> 26) & 0x3f) != 0x16 || (esr & 0xffff) != OC_EFI_BOOT_HVC) return 0;
    uint64_t start = pc-4;
    if (start < b->stubs || start-b->stubs >= OC_EFI_BOOT_STUB_BYTES ||
        ((start-b->stubs) & 7)) return 0;
    unsigned op = (unsigned)((start-b->stubs)/8);
    uint64_t status = OC_EFI_UNSUPPORTED;
    if (!b->memory->exited) {
        switch (op) {
        case 0: status = AllocatePages(b, r); break;
        case 1: status = OcEfiFree(b->memory, r[0], r[1], 0); break;
        case 2: status = GetMemoryMap(b, r); break;
        case 3: status = AllocatePool(b, r); break;
        case 4: {
            status = OC_EFI_NOT_FOUND;
            for (size_t i = 0; i < b->memory->count; ++i) {
                OcEfiAllocation a = b->memory->allocations[i];
                if (a.pool && a.base == r[0]) { status = OcEfiFree(b->memory, a.base, a.pages, 1); break; }
            }
            break;
        }
        case 5: status = r[0] == b->image_handle ? OcEfiExitBootServices(b->memory, r[1]) : OC_EFI_INVALID; break;
        default: break;
        }
    }
    r[0] = status;
    return 1;
}
