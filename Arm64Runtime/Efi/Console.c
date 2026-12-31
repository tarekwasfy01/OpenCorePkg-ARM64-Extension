/*
 * EFI table layout for a 64-bit AArch64 guest. All pointers in the table
 * are guest addresses. The guest calls the HVC trampoline using the EFI ABI.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Console.h"
#include "Bytes.h"

uint8_t *OcEfiGuestSpan(const OcEfiConsole *c, uint64_t address, size_t length)
{
    if (!c || !c->ram || !length || address < c->ram_base ||
        address - c->ram_base >= c->size ||
        length > c->size - (size_t)(address - c->ram_base)) return NULL;
    return c->ram + (size_t)(address - c->ram_base);
}
static int Overlap(uint64_t a, size_t alen, uint64_t b, size_t blen)
{
    return a < b + blen && b < a + alen;
}
int OcEfiConsoleInit(OcEfiConsole *c, void *ram, size_t size,
                     uint64_t st, uint64_t out, uint64_t stub)
{
    return OcEfiConsoleInitAt(c, ram, size, 0, st, out, stub);
}
int OcEfiConsoleInitAt(OcEfiConsole *c, void *ram, size_t size, uint64_t base,
                       uint64_t st, uint64_t out, uint64_t stub)
{
    if (!c || !ram || ((uintptr_t)ram & 7) || (base & 7) || size > UINT64_MAX - base ||
        (st & 7) || (out & 7) || (stub & 3)) return 0;
    OcEfiConsole window = { ram, size, base, 0, 0, 0 };
    uint8_t *table = OcEfiGuestSpan(&window, st, OC_EFI_SYSTEM_TABLE_SIZE);
    uint8_t *proto = OcEfiGuestSpan(&window, out, OC_EFI_TEXT_OUTPUT_SIZE);
    uint8_t *code = OcEfiGuestSpan(&window, stub, 8);
    if (!table || !proto || !code ||
        Overlap(st, OC_EFI_SYSTEM_TABLE_SIZE, out, OC_EFI_TEXT_OUTPUT_SIZE) ||
        Overlap(st, OC_EFI_SYSTEM_TABLE_SIZE, stub, 8) ||
        Overlap(out, OC_EFI_TEXT_OUTPUT_SIZE, stub, 8)) return 0;
    for (unsigned i = 0; i < OC_EFI_SYSTEM_TABLE_SIZE; ++i) table[i] = 0;
    for (unsigned i = 0; i < OC_EFI_TEXT_OUTPUT_SIZE; ++i) proto[i] = 0;
    EfiPut(table, UINT64_C(0x5453595320494249), 8); /* EFI_SYSTEM_TABLE_SIGNATURE */
    EfiPut(table + 8, 0x0002001f, 4); /* UEFI 2.31 */
    EfiPut(table + 12, OC_EFI_SYSTEM_TABLE_SIZE, 4);
    EfiPut(table + 64, out, 8); /* ConOut */
    EfiUpdateTableCrc(table, OC_EFI_SYSTEM_TABLE_SIZE);
    EfiPut(proto + 8, stub, 8); /* OutputString */
    EfiPut(code, UINT32_C(0xd4000002) | ((uint32_t)OC_EFI_CONSOLE_HVC << 5), 4);
    EfiPut(code + 4, UINT32_C(0xd65f03c0), 4); /* RET */
    c->ram = ram; c->size = size; c->ram_base = base;
    c->system_table = st; c->text_output = out; c->trampoline = stub;
    return 1;
}
uint64_t OcEfiConsoleOutput(const OcEfiConsole *c, uint64_t this_pointer,
                            uint64_t string, OcEfiConsoleSink sink, void *context)
{
    /* EFI_INVALID_PARAMETER and EFI_SUCCESS, in 64-bit EFI_STATUS form. */
    const uint64_t invalid = UINT64_C(0x8000000000000002);
    if (!c || !c->ram || !sink || this_pointer != c->text_output || (string & 1))
        return invalid;
    for (size_t n = 0; n < OC_EFI_CONSOLE_MAX_CHARS; ++n) {
        if (string > UINT64_MAX - n*2) return invalid;
        const uint8_t *p = OcEfiGuestSpan(c, string + n*2, 2);
        if (!p) return invalid;
        uint16_t ch = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
        if (!ch) { sink(context, (const uint16_t *)OcEfiGuestSpan(c, string, 2), n); return 0; }
    }
    return invalid;
}

int OcEfiConsoleDispatch(const OcEfiConsole *c, uint64_t pc, uint64_t esr,
                         uint64_t *x0, uint64_t x1, OcEfiConsoleSink sink, void *context)
{
    if (!c || !x0 || c->trampoline > UINT64_MAX - 4 || pc != c->trampoline + 4 ||
        ((esr >> 26) & 0x3f) != 0x16 || (esr & 0xffff) != OC_EFI_CONSOLE_HVC)
        return 0;
    *x0 = OcEfiConsoleOutput(c, *x0, x1, sink, context);
    return 1;
}
