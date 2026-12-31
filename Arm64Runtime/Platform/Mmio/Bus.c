/*
 * Bounded physical device address map.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Bus.h"

void OcMmioInit(OcMmioBus *bus) { if (bus) bus->count = 0; }

int OcMmioRegister(OcMmioBus *bus, uint64_t base, uint64_t size,
                   OcMmioAccess access, void *context)
{
    if (!bus || !access || !size || size > UINT64_MAX - base ||
        bus->count >= OC_MMIO_MAX_REGIONS) return 0;
    for (size_t i = 0; i < bus->count; i++) {
        const OcMmioRegion *r = &bus->regions[i];
        if (base < r->base + r->size && r->base < base + size) return 0;
    }
    bus->regions[bus->count++] = (OcMmioRegion){base, size, access, context};
    return 1;
}

OcMmioStatus OcMmioTransfer(const OcMmioBus *bus, uint64_t address,
                            unsigned size, int write, uint64_t *value)
{
    if (!bus || !value || (size != 1 && size != 2 && size != 4 && size != 8))
        return OcMmioFault;
    if (size - 1 > UINT64_MAX - address) return OcMmioFault;
    for (size_t i = 0; i < bus->count; i++) {
        const OcMmioRegion *r = &bus->regions[i];
        if (address < r->base) {
            if (r->base - address < size) return OcMmioFault;
            continue;
        }
        if (address - r->base >= r->size) continue;
        uint64_t offset = address - r->base;
        if ((address & (size - 1)) || size > r->size - offset) return OcMmioFault;
        return r->access(r->context, offset, size, !!write, value) ? OcMmioOk : OcMmioFault;
    }
    return OcMmioUnmapped;
}
