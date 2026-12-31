/*
 * Host tests for the restricted EL1 exception model.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "El1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    for (unsigned mode = 0; mode <= 5; mode++) {
        if (mode != 0 && mode != 4 && mode != 5) continue;
        OcEl1State s = { .vbar = 0x8000, .sp_el1 = 0x9000, .sp_el0 = 0xa000 };
        OcEl1Frame f = { .sp = 0xb000, .pc = 0x1000, .pstate = 0xa0000040 | mode };
        uint64_t saved = f.pstate;
        assert(OcEl1Step(&s, &f, 0xd4024681));
        assert(s.elr == 0x1004 && s.spsr == saved);
        assert(s.esr == ((UINT64_C(0x15) << 26) | (UINT64_C(1) << 25) | 0x1234));
        assert(f.pc == 0x8000 + (mode == 0 ? 0x400 : mode == 4 ? 0 : 0x200));
        assert(f.sp == (mode == 5 ? 0xb000 : 0x9000) && (f.pstate & 15) == 5);
        assert(OcEl1Step(&s, &f, 0xd69f03e0));
        assert(f.pc == 0x1004 && f.sp == 0xb000 && f.pstate == saved);
    }
    for (unsigned mode = 0; mode <= 5; mode++) {
        if (mode != 0 && mode != 4 && mode != 5) continue;
        OcEl1State irq = { .vbar = 0x8000, .sp_el1 = 0x9000, .esr = 123 };
        OcEl1Frame frame = { .sp = 0xb000, .pc = 0x1000, .pstate = 0xa0000080 | mode };
        assert(!OcEl1Irq(&irq, &frame));
        frame.pstate &= ~UINT64_C(0x80);
        uint64_t saved = frame.pstate;
        assert(OcEl1Irq(&irq, &frame));
        assert(frame.pc == 0x8000 + (mode == 0 ? 0x480 : mode == 4 ? 0x80 : 0x280));
        assert(irq.elr == 0x1000 && irq.spsr == saved && irq.esr == 123);
        assert(!OcEl1Irq(&irq, &frame));
        assert(OcEl1Step(&irq, &frame, 0xd69f03e0));
        assert(frame.pc == 0x1000 && frame.sp == 0xb000 && frame.pstate == saved);
    }
    OcEl1State s = { .vbar = 1 }, original;
    OcEl1Frame f = { .sp = 1, .pc = 4, .pstate = 0 }, before;
    memcpy(&original, &s, sizeof(s)); memcpy(&before, &f, sizeof(f));
    assert(!OcEl1Step(&s, &f, 0xd4000001));
    assert(!memcmp(&original, &s, sizeof(s)) && !memcmp(&before, &f, sizeof(f)));
    assert(!OcEl1Step(&s, &f, 0xd69f03e0));
    puts("PASS EL1 SVC/ERET modes and rejection");
    return 0;
}
