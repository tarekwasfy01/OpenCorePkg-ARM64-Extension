/*
 * Single-CPU GICv3 register model. Group 1 non-secure interrupts only.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_GICV3_H
#define OC_GICV3_H
#include "../Mmio/Bus.h"

#define OC_GIC_IRQS 128
#define OC_GIC_VIRTUAL_TIMER 27

typedef struct {
    uint8_t enabled[OC_GIC_IRQS], group[OC_GIC_IRQS];
    uint8_t pending[OC_GIC_IRQS], level[OC_GIC_IRQS], active[OC_GIC_IRQS];
    uint8_t priority[OC_GIC_IRQS];
    uint64_t route[OC_GIC_IRQS];
    uint8_t distributor_enabled, cpu_enabled, pmr, awake;
} OcGicV3;

void OcGicInit(OcGicV3 *gic);
int OcGicSetLine(OcGicV3 *gic, unsigned id, int asserted);
int OcGicIrq(const OcGicV3 *gic);
int OcGicDistributor(void *context, uint64_t offset, unsigned size, int write, uint64_t *value);
int OcGicRedistributor(void *context, uint64_t offset, unsigned size, int write, uint64_t *value);
/* Return 1 for a recognized ICC register, 0 otherwise. */
int OcGicCpuRegister(OcGicV3 *gic, uint32_t instruction, uint64_t *value, int *read);
#endif
