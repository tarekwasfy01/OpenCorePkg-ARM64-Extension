/*
 * VMApple under TCG reports the pointer-authentication firmware calls as
 * unsupported, matching the behavior described by qemu-reims-vgpu a52f4a20.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Smccc.h"

int OcVmappleSmccc(uint16_t immediate, uint64_t *x0)
{
    if (!x0 || immediate != 0 ||
        (*x0 & UINT64_C(0xffffff00)) != UINT64_C(0xc1000000) ||
        (*x0 >> 32) != 0) return 0;
    *x0 = UINT64_MAX; /* SMCCC_RET_NOT_SUPPORTED */
    return 1;
}
