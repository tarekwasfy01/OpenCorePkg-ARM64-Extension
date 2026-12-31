/*
 * Virtual counter and compare registers. Time is supplied by the machine.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "GenericTimer.h"

static int Expired(const OcGenericTimer *t)
{
    /* Compare modulo 2^64. Deadlines must be within 2^63 ticks. */
    return ((t->counter - t->compare) >> 63) == 0;
}

int OcTimerInit(OcGenericTimer *t, uint32_t frequency)
{
    if (!t || !frequency) return 0;
    t->counter = t->compare = 0;
    t->frequency = frequency;
    t->control = 0;
    return 1;
}

void OcTimerAdvance(OcGenericTimer *t, uint64_t ticks) { t->counter += ticks; }
void OcTimerWriteControl(OcGenericTimer *t, uint32_t value) { t->control = value & 3; }
void OcTimerWriteCompare(OcGenericTimer *t, uint64_t value) { t->compare = value; }
void OcTimerWriteValue(OcGenericTimer *t, uint32_t value)
{
    /* Sign extend the 32-bit TVAL without implementation-defined casts. */
    uint64_t delta = value;
    if (value & UINT32_C(0x80000000)) delta |= UINT64_C(0xffffffff00000000);
    t->compare = t->counter + delta;
}
uint32_t OcTimerReadControl(const OcGenericTimer *t)
{
    /* ISTATUS is architecturally UNKNOWN when disabled; return zero. */
    return t->control | (((t->control & 1) && Expired(t)) ? 4u : 0u);
}
uint32_t OcTimerReadValue(const OcGenericTimer *t) { return (uint32_t)(t->compare - t->counter); }
int OcTimerIrq(const OcGenericTimer *t) { return (OcTimerReadControl(t) & 7) == 5; }

int OcTimerSystemRegister(OcGenericTimer *t, uint32_t insn, uint64_t *value)
{
    if (!t || !value) return 0;
    uint32_t op = insn & UINT32_C(0xffffffe0);
    uint64_t input = *value;
    if ((insn & 31) == 31) input = 0;
    switch (op) {
    case 0xd53be000: *value = t->frequency; break; /* CNTFRQ_EL0 */
    case 0xd53be040: *value = t->counter; break;   /* CNTVCT_EL0 */
    case 0xd53be300: *value = OcTimerReadValue(t); break;
    case 0xd53be320: *value = OcTimerReadControl(t); break;
    case 0xd53be340: *value = t->compare; break;
    case 0xd51be300: OcTimerWriteValue(t, (uint32_t)input); break;
    case 0xd51be320: OcTimerWriteControl(t, (uint32_t)input); break;
    case 0xd51be340: OcTimerWriteCompare(t, input); break;
    default: return 0;
    }
    return 1;
}
