/*
 * VMApple guest configuration RAM.
 * Layout: steelbrain/qemu-reims-vgpu, hw/vmapple/cfg.c, b95dc452.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_VMAPPLE_CONFIG_PAGE_H
#define OC_VMAPPLE_CONFIG_PAGE_H
#include <stddef.h>
#include <stdint.h>

#define OC_VMAPPLE_CONFIG_SIZE 0x10000U
#define OC_VMAPPLE_CONFIG_BASE 0x400000ULL

typedef struct {
  uint64_t ecid, ram_size;
  uint32_t cpu_count, random_seed;
  const char *serial, *region, *model, *soc;
  const uint8_t *mac_en0, *mac_en1, *mac_wifi0, *mac_bt0;
} OcVmappleConfig;

/* Write the little-endian configuration page. Strings must fit 31 bytes.
 * Optional MAC pointers address six bytes each. Returns zero on invalid input.
 * The current single-CPU runtime accepts only cpu_count == 1.
 */
int OcVmappleConfigInit(void *page, size_t size, const OcVmappleConfig *config);
#endif
