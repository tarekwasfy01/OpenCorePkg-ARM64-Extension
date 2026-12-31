/*
 * Single-owner interface to the bounded QEMU TCG adapter.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_RUNTIME_TCG_H
#define OC_RUNTIME_TCG_H
#include "Runtime/ProbeState.h"

int OcTcgProbePrepare(void *buffer, size_t size, const unsigned *words,
                      size_t count, unsigned index);
uintptr_t OcTcgProbeExecute(void *state, unsigned index);
void OcTcgProbeResetBlocks(void);
void OcTcgProbeRelease(void);
#endif
