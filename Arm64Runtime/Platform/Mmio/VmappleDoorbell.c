/*
 * Model the unimplemented VMApple DMA doorbell as an unanswered device.
 * Reference: steelbrain/qemu-reims-vgpu commit 58a6f887.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "VmappleDoorbell.h"

int OcVmappleDoorbell(void *context, uint64_t offset, unsigned size,
                     int write, uint64_t *value)
{
    (void)context; (void)offset; (void)size;
    if (!value) return 0;
    if (!write) *value = 0;
    return 1;
}
