/*
 * Bounded VMApple firmware execution.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_VMAPPLE_RUN_H
#define OC_VMAPPLE_RUN_H
#include "Machine.h"

typedef struct {
  ARM64_TCG_CPU_STATE cpu;
  ARM64_TCG_EXIT last_exit;
  ARM64_TCG_STATS stats;
  UINT64 instructions;
} OcVmappleResult;

/* Execute firmware already copied into AuxRam. All memory and device
 * callbacks remain caller-owned. A limit is mandatory. The timer advances
 * deterministically by one 24 MHz tick per executed instruction in this
 * diagnostic runner. A real-time machine scheduler is still required.
 *
 * EFI_TIMEOUT means the instruction budget was reached. Other errors retain
 * the last guest exit in result where available. This routine requires active
 * EFI boot services and returns to the caller.
 */
EFI_STATUS
OcVmappleRun(OcVmappleMachine *machine, CONST ARM64_TCG_RUNTIME_CONFIG *memory,
             CONST OcVmappleConfig *config, CONST OcVmappleHost *host,
             UINT64 instruction_limit, OcVmappleResult *result);
#endif
