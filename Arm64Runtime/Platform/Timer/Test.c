/*
 * Generic timer register and IRQ behavior.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "GenericTimer.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    OcGenericTimer t;
    assert(!OcTimerInit(&t, 0) && OcTimerInit(&t, 24000000));
    OcTimerAdvance(&t, 100);
    OcTimerWriteValue(&t, 10);
    OcTimerWriteControl(&t, 1);
    assert(OcTimerReadValue(&t) == 10 && !OcTimerIrq(&t));
    OcTimerAdvance(&t, 9);
    assert(!OcTimerIrq(&t));
    OcTimerAdvance(&t, 1);
    assert(OcTimerReadControl(&t) == 5 && OcTimerIrq(&t));
    OcTimerWriteControl(&t, 3);
    assert(OcTimerReadControl(&t) == 7 && !OcTimerIrq(&t));
    OcTimerWriteControl(&t, 0);
    assert(OcTimerReadControl(&t) == 0);
    OcTimerWriteValue(&t, UINT32_MAX);
    OcTimerWriteControl(&t, 1);
    assert(OcTimerIrq(&t) && OcTimerReadValue(&t) == UINT32_MAX);
    t.counter = UINT64_MAX - 2;
    OcTimerWriteValue(&t, 5);
    OcTimerAdvance(&t, 4);
    assert(!OcTimerIrq(&t));
    OcTimerAdvance(&t, 1);
    assert(OcTimerIrq(&t));
    puts("PASS virtual generic timer control, compare and wraparound");
    return 0;
}
