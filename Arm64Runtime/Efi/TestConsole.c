/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "Console.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void Sink(void *context, const uint16_t *text, size_t n)
{
    assert(n == 2 && text[0] == 'O' && text[1] == 'K');
    ++*(unsigned *)context;
}
int main(void)
{
    uint64_t ram[1024] = {0};
    OcEfiConsole c;
    unsigned calls = 0;
    assert(!OcEfiConsoleInit(&c, ram, sizeof(ram), 0x100, 0x110, 0x300));
    assert(!OcEfiConsoleInit(&c, ram, sizeof(ram), 0x100, 0x200, sizeof(ram)));
    assert(OcEfiConsoleInit(&c, ram, sizeof(ram), 0x100, 0x200, 0x300));
    uint16_t *text = (uint16_t *)((uint8_t *)ram + 0x400);
    text[0] = 'O'; text[1] = 'K'; text[2] = 0;
    assert(!OcEfiConsoleOutput(&c, 0x200, 0x400, Sink, &calls) && calls == 1);
    uint64_t x0 = 0x200, esr = (UINT64_C(0x16) << 26) | OC_EFI_CONSOLE_HVC;
    assert(!OcEfiConsoleDispatch(&c, 0x308, esr, &x0, 0x400, Sink, &calls));
    assert(!OcEfiConsoleDispatch(&c, 0x304, esr ^ (UINT64_C(1) << 26), &x0, 0x400, Sink, &calls));
    assert(!OcEfiConsoleDispatch(&c, 0x304, esr ^ 1, &x0, 0x400, Sink, &calls));
    assert(x0 == 0x200 && OcEfiConsoleDispatch(&c, 0x304, esr, &x0, 0x400, Sink, &calls));
    assert(x0 == 0 && calls == 2);
    assert(OcEfiConsoleOutput(&c, 0x201, 0x400, Sink, &calls));
    ram[1023] = UINT64_C(1) << 48;
    assert(OcEfiConsoleOutput(&c, 0x200, sizeof(ram)-2, Sink, &calls));
    assert(OcEfiConsoleOutput(&c, 0x200, UINT64_MAX, Sink, &calls));
    puts("PASS EFI console layout and bounds");
}
