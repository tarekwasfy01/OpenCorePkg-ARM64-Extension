/*
 * MMIO range and VMApple doorbell tests.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "VmappleDoorbell.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    OcMmioBus bus;
    uint64_t value = 123;
    OcMmioInit(&bus);
    assert(OcMmioRegister(&bus, OC_VMAPPLE_DMA_CONFIG_BASE, 8, OcVmappleDoorbell, NULL));
    assert(!OcMmioRegister(&bus, OC_VMAPPLE_DMA_CONFIG_BASE + 4, 8, OcVmappleDoorbell, NULL));
    assert(!OcMmioRegister(&bus, UINT64_MAX - 2, 8, OcVmappleDoorbell, NULL));
    assert(OcMmioTransfer(&bus, OC_VMAPPLE_DMA_CONFIG_BASE, 8, 1, &value) == OcMmioOk);
    assert(OcMmioTransfer(&bus, OC_VMAPPLE_DMA_CONFIG_BASE, 8, 0, &value) == OcMmioOk && value == 0);
    assert(OcMmioTransfer(&bus, OC_VMAPPLE_DMA_CONFIG_BASE + 7, 2, 0, &value) == OcMmioFault);
    assert(OcMmioTransfer(&bus, OC_VMAPPLE_DMA_CONFIG_BASE - 4, 8, 0, &value) == OcMmioFault);
    assert(OcMmioTransfer(&bus, UINT64_MAX, 8, 0, &value) == OcMmioFault);
    assert(OcMmioTransfer(&bus, 0x1000, 4, 0, &value) == OcMmioUnmapped);
    puts("PASS MMIO ranges and VMApple doorbell");
    return 0;
}
