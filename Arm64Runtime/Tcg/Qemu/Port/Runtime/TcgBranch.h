/*
 * Terminal branch lowering for the EFI probe.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_TCG_BRANCH_H
#define OC_TCG_BRANCH_H
#include "ProbeDecode.h"
void OcTcgEmitBranch(const OcProbeInstruction *instruction, unsigned count);
void OcTcgCondition(TCGv_i64 result, TCGv_i64 tmp, unsigned cond);
#endif
