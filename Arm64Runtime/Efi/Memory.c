/*
 * Single-CPU EFI allocation arena. Addresses are guest physical addresses.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Memory.h"

static void Put(uint8_t *p, uint64_t value, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) p[i] = (uint8_t)(value >> (8*i));
}
static uint64_t End(const OcEfiAllocation *a) { return a->base + a->pages * OC_EFI_PAGE_SIZE; }
static int ValidType(uint32_t type) { return type >= 1 && type <= 14 && type != 7 && type != 8; }

int OcEfiMemoryInit(OcEfiMemory *m, uint64_t base, uint64_t pages)
{
    if (!m || !base || (base & 4095) || !pages ||
        pages > (UINT64_MAX - base) / OC_EFI_PAGE_SIZE) return 0;
    m->base = base; m->pages = pages; m->key = 1; m->count = 0; m->exited = 0;
    return 1;
}
static void Insert(OcEfiMemory *m, size_t at, OcEfiAllocation a)
{
    for (size_t i = m->count; i > at; --i) m->allocations[i] = m->allocations[i-1];
    m->allocations[at] = a; ++m->count; ++m->key;
}
uint64_t OcEfiAllocate(OcEfiMemory *m, unsigned policy, uint32_t type,
                       uint64_t pages, uint64_t *address, int pool)
{
    if (!m || !address || m->exited || policy > 2 || !ValidType(type) ||
        !pages || pages > UINT64_MAX / OC_EFI_PAGE_SIZE ||
        (pool && policy != 0)) return OC_EFI_INVALID;
    if (m->count == OC_EFI_MAX_ALLOCATIONS) return OC_EFI_OUT_OF_RESOURCES;
    uint64_t bytes = pages * OC_EFI_PAGE_SIZE;
    uint64_t start = m->base, end = m->base + m->pages * OC_EFI_PAGE_SIZE;
    size_t chosen = m->count;
    uint64_t result = 0;
    for (size_t i = 0; i <= m->count; ++i) {
        uint64_t stop = i == m->count ? end : m->allocations[i].base;
        if (stop >= start && stop - start >= bytes) {
            uint64_t candidate = start;
            if (policy == 1) {
                /* The requested maximum includes the final byte. */
                uint64_t last = stop - 1 < *address ? stop - 1 : *address;
                if (last >= start && last - start >= bytes - 1)
                    candidate = (last - (bytes - 1)) & ~UINT64_C(4095);
                else candidate = 0;
                if (candidate < start) candidate = 0;
            } else if (policy == 2) {
                candidate = *address;
                if ((candidate & 4095) || candidate < start ||
                    candidate > stop - bytes) candidate = 0;
            }
            if (candidate && (policy != 1 || candidate > result)) {
                result = candidate; chosen = i;
                if (policy != 1) break;
            }
        }
        if (i < m->count) start = End(&m->allocations[i]);
    }
    if (!result) return OC_EFI_OUT_OF_RESOURCES;
    OcEfiAllocation a = { result, pages, type, (uint8_t)!!pool };
    Insert(m, chosen, a);
    *address = result;
    return OC_EFI_SUCCESS;
}
uint64_t OcEfiFree(OcEfiMemory *m, uint64_t address, uint64_t pages, int pool)
{
    if (!m || m->exited || (address & 4095) || !pages ||
        pages > (UINT64_MAX - address) / OC_EFI_PAGE_SIZE) return OC_EFI_INVALID;
    uint64_t end = address + pages * OC_EFI_PAGE_SIZE;
    for (size_t i = 0; i < m->count; ++i) {
        OcEfiAllocation a = m->allocations[i];
        if (a.pool != !!pool || address < a.base || end > End(&a)) continue;
        if (pool && (address != a.base || pages != a.pages)) return OC_EFI_INVALID;
        uint64_t left = (address - a.base) / OC_EFI_PAGE_SIZE;
        uint64_t right = (End(&a) - end) / OC_EFI_PAGE_SIZE;
        if (left && right && m->count == OC_EFI_MAX_ALLOCATIONS)
            return OC_EFI_OUT_OF_RESOURCES;
        if (left) {
            m->allocations[i].pages = left;
            if (right) {
                a.base = end; a.pages = right;
                Insert(m, i + 1, a);
                return OC_EFI_SUCCESS;
            }
        } else if (right) {
            m->allocations[i].base = end; m->allocations[i].pages = right;
        } else {
            for (size_t j = i + 1; j < m->count; ++j) m->allocations[j-1] = m->allocations[j];
            --m->count;
        }
        ++m->key;
        return OC_EFI_SUCCESS;
    }
    return OC_EFI_NOT_FOUND;
}
static void Descriptor(uint8_t *p, uint32_t type, uint64_t base, uint64_t pages)
{
    Put(p, type, 4); Put(p+4, 0, 4); Put(p+8, base, 8);
    Put(p+16, 0, 8); Put(p+24, pages, 8); Put(p+32, 8, 8); /* EFI_MEMORY_WB */
}
uint64_t OcEfiMemoryMap(const OcEfiMemory *m, void *buffer, size_t *bytes, uint64_t *key)
{
    if (!m || !bytes || !key || m->exited) return OC_EFI_INVALID;
    size_t count = 0;
    uint64_t cursor = m->base, end = cursor + m->pages * OC_EFI_PAGE_SIZE;
    for (size_t i = 0; i < m->count; ++i) {
        if (cursor < m->allocations[i].base) ++count;
        ++count; cursor = End(&m->allocations[i]);
    }
    if (cursor < end) ++count;
    size_t needed = count * OC_EFI_DESCRIPTOR_SIZE;
    if (!buffer || *bytes < needed) { *bytes = needed; return OC_EFI_BUFFER_TOO_SMALL; }
    uint8_t *p = buffer;
    cursor = m->base;
    for (size_t i = 0; i < m->count; ++i) {
        const OcEfiAllocation *a = &m->allocations[i];
        if (cursor < a->base) {
            Descriptor(p, 7, cursor, (a->base - cursor) / OC_EFI_PAGE_SIZE);
            p += OC_EFI_DESCRIPTOR_SIZE;
        }
        Descriptor(p, a->type, a->base, a->pages); p += OC_EFI_DESCRIPTOR_SIZE;
        cursor = End(a);
    }
    if (cursor < end) Descriptor(p, 7, cursor, (end - cursor) / OC_EFI_PAGE_SIZE);
    *bytes = needed; *key = m->key;
    return OC_EFI_SUCCESS;
}
uint64_t OcEfiExitBootServices(OcEfiMemory *m, uint64_t key)
{
    if (!m || m->exited || key != m->key) return OC_EFI_INVALID;
    m->exited = 1;
    return OC_EFI_SUCCESS;
}
