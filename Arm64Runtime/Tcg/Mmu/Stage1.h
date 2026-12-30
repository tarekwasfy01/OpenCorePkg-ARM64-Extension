/*
 * Bounded AArch64 EL1 stage-1 page-table walker.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_ARM64_STAGE1_H
#define OC_ARM64_STAGE1_H
#include <stddef.h>
#include <stdint.h>

typedef enum {
    OcS1Read, OcS1Write, OcS1Execute
} OcS1Access;

typedef enum {
    OcS1Ok, OcS1InvalidConfig, OcS1Address, OcS1Translation, OcS1AccessFlag,
    OcS1Permission, OcS1Physical
} OcS1Status;

/* One TTBR region. Only 48-bit-or-smaller output addresses, TBI disabled,
 * hardware AF/dirty updates disabled, and ordinary VMSAv8-64 descriptors.
 * Root must be aligned to the selected granule. Upper selects TTBR1. */
typedef struct {
    uint64_t root;
    unsigned granule_bits;  /* 12 or 14 */
    unsigned va_bits;       /* 25 through 48 */
    unsigned upper;         /* 0: lower region, 1: upper region */
    unsigned el0;           /* 0: privileged EL1, 1: unprivileged EL0 */
    unsigned wxn;           /* SCTLR_EL1.WXN */
} OcS1Config;

typedef struct {
    uint64_t physical;
    uint64_t contiguous;    /* bytes remaining in the leaf mapping */
    unsigned level;
    OcS1Status status;
} OcS1Result;

/* Read exactly eight little-endian bytes from guest physical memory.
 * Return zero when the address is not backed by readable memory. */
typedef int (*OcS1Read64)(void *context, uint64_t physical, uint64_t *value);

/* This walker does not implement stage 2, TLBs, tagged addresses, PAN, HPD,
 * LPA2, permission indirection, or hardware descriptor updates. The caller
 * must reject guest configurations using those features before calling. */
/* Decode a supported EL1 register configuration. Rejects disabled MMUs,
 * disabled regions and unsupported TCR features. TTBR ASID and CnP are
 * ignored; root alignment must satisfy the walker contract. */
OcS1Status OcS1ConfigFromRegisters(uint64_t tcr, uint64_t ttbr, uint64_t sctlr,
                                  unsigned upper, unsigned el0, OcS1Config *out);
int OcS1ValidConfig(const OcS1Config *config);
OcS1Status OcS1Translate(const OcS1Config *config, uint64_t virtual_address,
                       OcS1Access access, OcS1Read64 read64, void *context,
                       OcS1Result *result);
#endif
