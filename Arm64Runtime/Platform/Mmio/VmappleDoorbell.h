/*
 * VMApple DMA configuration doorbell compatibility.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_VMAPPLE_DOORBELL_H
#define OC_VMAPPLE_DOORBELL_H
#include "Bus.h"
#define OC_VMAPPLE_DMA_CONFIG_BASE UINT64_C(0x004ffff8)
/* Unanswered DMA requests are ignored, as in the vmapple TCG fix. */
int OcVmappleDoorbell(void *context, uint64_t offset, unsigned size,
                     int write, uint64_t *value);
#endif
