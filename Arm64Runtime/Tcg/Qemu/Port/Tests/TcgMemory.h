/*
 * Flat-memory test lowering. Include after the QEMU TCG headers.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_TCG_MEMORY_H
#define OC_TCG_MEMORY_H
#include "ProbeDecode.h"
void OcTcgEmitMemory(const OcProbeInstruction *instruction, unsigned index);
#endif
