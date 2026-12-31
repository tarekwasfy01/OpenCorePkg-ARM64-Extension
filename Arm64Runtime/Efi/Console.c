/*
 * EFI table layout for a 64-bit AArch64 guest. All pointers in the table
 * are guest addresses. The guest calls the HVC trampoline using the EFI ABI.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Console.h"

static int Span(size_t size, uint64_t start, size_t length)
{
    return start <= size && length <= size - (size_t)start;
}
static int Overlap(uint64_t a, size_t alen, uint64_t b, size_t blen)
{
    return a < b + blen && b < a + alen;
}
static void Put(uint8_t *p, uint64_t v, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) p[i] = (uint8_t)(v >> (8*i));
}
static uint32_t Crc(const uint8_t *p, size_t size)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < size; ++i) {
        crc ^= p[i];
        for (unsigned j = 0; j < 8; ++j)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return ~crc;
}
int OcEfiConsoleInit(OcEfiConsole *c, void *ram, size_t size,
                     uint64_t st, uint64_t out, uint64_t stub)
{
    if (!c || !ram || ((uintptr_t)ram & 7) || (st & 7) || (out & 7) || (stub & 3) ||
        !Span(size, st, OC_EFI_SYSTEM_TABLE_SIZE) ||
        !Span(size, out, OC_EFI_TEXT_OUTPUT_SIZE) || !Span(size, stub, 8) ||
        Overlap(st, OC_EFI_SYSTEM_TABLE_SIZE, out, OC_EFI_TEXT_OUTPUT_SIZE) ||
        Overlap(st, OC_EFI_SYSTEM_TABLE_SIZE, stub, 8) ||
        Overlap(out, OC_EFI_TEXT_OUTPUT_SIZE, stub, 8)) return 0;
    uint8_t *p = ram, *table = p + st, *proto = p + out, *code = p + stub;
    for (unsigned i = 0; i < OC_EFI_SYSTEM_TABLE_SIZE; ++i) table[i] = 0;
    for (unsigned i = 0; i < OC_EFI_TEXT_OUTPUT_SIZE; ++i) proto[i] = 0;
    Put(table, UINT64_C(0x5453595320494249), 8); /* EFI_SYSTEM_TABLE_SIGNATURE */
    Put(table + 8, 0x0002001f, 4); /* UEFI 2.31 */
    Put(table + 12, OC_EFI_SYSTEM_TABLE_SIZE, 4);
    Put(table + 64, out, 8); /* ConOut */
    Put(table + 16, Crc(table, OC_EFI_SYSTEM_TABLE_SIZE), 4);
    Put(proto + 8, stub, 8); /* OutputString */
    Put(code, UINT32_C(0xd4000002) | ((uint32_t)OC_EFI_CONSOLE_HVC << 5), 4);
    Put(code + 4, UINT32_C(0xd65f03c0), 4); /* RET */
    c->ram = p; c->size = size;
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
        if (string > UINT64_MAX - n*2 || !Span(c->size, string + n*2, 2)) return invalid;
        const uint8_t *p = c->ram + string + n*2;
        uint16_t ch = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
        if (!ch) { sink(context, (const uint16_t *)(c->ram + string), n); return 0; }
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
