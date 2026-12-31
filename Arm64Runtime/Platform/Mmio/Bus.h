/*
 * Physical MMIO bus for the single-vCPU machine.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_MMIO_BUS_H
#define OC_MMIO_BUS_H
#include <stdint.h>
#include <stddef.h>

#define OC_MMIO_MAX_REGIONS 32

typedef enum { OcMmioUnmapped, OcMmioOk, OcMmioFault } OcMmioStatus;
typedef int (*OcMmioAccess)(void *context, uint64_t offset, unsigned size,
                            int write, uint64_t *value);
typedef struct {
    uint64_t base, size;
    OcMmioAccess access;
    void *context;
} OcMmioRegion;

typedef struct {
    size_t count;
    OcMmioRegion regions[OC_MMIO_MAX_REGIONS];
} OcMmioBus;

void OcMmioInit(OcMmioBus *bus);
int OcMmioRegister(OcMmioBus *bus, uint64_t base, uint64_t size,
                   OcMmioAccess access, void *context);
OcMmioStatus OcMmioTransfer(const OcMmioBus *bus, uint64_t address,
                            unsigned size, int write, uint64_t *value);
#endif
