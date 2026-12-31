/*
 * Flat-memory test ABI. The first 34 words match ARM64_TCG_CPU_STATE.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_PROBE_STATE_H
#define OC_PROBE_STATE_H
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint64_t x[31], sp, pc, pstate;
    void *ram;
    uint64_t ram_size, fault_address, fault, address_bias;
} OcProbeState;

_Static_assert(offsetof(OcProbeState, pc) == 32 * 8, "PC offset");
_Static_assert(offsetof(OcProbeState, pstate) == 33 * 8, "PSTATE offset");
_Static_assert(offsetof(OcProbeState, ram) == 34 * 8, "RAM offset");
_Static_assert(offsetof(OcProbeState, fault) == 37 * 8, "fault offset");
#endif
