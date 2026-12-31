/*
 * VMApple pointer-authentication firmware call handling.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_VMAPPLE_SMCCC_H
#define OC_VMAPPLE_SMCCC_H
#include <stdint.h>

/* Return 1 only for a recognized HVC immediate and function ID.
 * Other calls remain visible to the caller for normal HVC dispatch. */
int OcVmappleSmccc(uint16_t immediate, uint64_t *x0);
#endif
