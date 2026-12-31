/*
 * Deterministic AArch64 virtual generic timer state.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_GENERIC_TIMER_H
#define OC_GENERIC_TIMER_H
#include <stdint.h>

typedef struct {
    uint64_t counter, compare;
    uint32_t frequency, control;
} OcGenericTimer;

/* Initialize a timer driven by explicit guest counter ticks. */
int OcTimerInit(OcGenericTimer *timer, uint32_t frequency);
void OcTimerAdvance(OcGenericTimer *timer, uint64_t ticks);
void OcTimerWriteControl(OcGenericTimer *timer, uint32_t value);
void OcTimerWriteCompare(OcGenericTimer *timer, uint64_t value);
void OcTimerWriteValue(OcGenericTimer *timer, uint32_t value);
uint32_t OcTimerReadControl(const OcGenericTimer *timer);
uint32_t OcTimerReadValue(const OcGenericTimer *timer);
/* Handle the EL1 virtual timer system-register encodings. Returns 1 if
 * recognized, 0 otherwise. Reads use *value as the destination. */
int OcTimerSystemRegister(OcGenericTimer *timer, uint32_t instruction, uint64_t *value);
int OcTimerIrq(const OcGenericTimer *timer);
#endif
