/*
 * VMApple config block, adapted from QEMU's hw/vmapple/cfg.c.
 * Copyright © 2023 Amazon.com, Inc. or its affiliates. All Rights Reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ConfigPage.h"

static void
PutLe(uint8_t *p, uint64_t value, unsigned bytes)
{
  unsigned i;
  for (i = 0; i < bytes; ++i) {
    p[i] = (uint8_t)value;
    value >>= 8;
  }
}

static int
StringFits(const char *text)
{
  unsigned i;
  if (!text) return 1;
  for (i = 0; i < 32; ++i) if (!text[i]) return 1;
  return 0;
}

static void
PutString(uint8_t *p, const char *text)
{
  unsigned i = 0;
  if (text) while (text[i]) { p[i] = (uint8_t)text[i]; ++i; }
}

int
OcVmappleConfigInit(void *page, size_t size, const OcVmappleConfig *config)
{
  uint8_t *p = page;
  const uint8_t *mac[4];
  unsigned i, j;
  if (!p || size < OC_VMAPPLE_CONFIG_SIZE || !config ||
      config->cpu_count != 1 || !config->ram_size ||
      !StringFits(config->serial) || !StringFits(config->region) ||
      !StringFits(config->model) || !StringFits(config->soc)) return 0;
  for (i = 0; i < OC_VMAPPLE_CONFIG_SIZE; ++i) p[i] = 0;
  PutLe(p + 0x000, 2, 4);
  PutLe(p + 0x004, config->cpu_count, 4);
  PutLe(p + 0x008, 1, 4);
  PutLe(p + 0x00c, 1, 4);
  PutLe(p + 0x010, 0x20, 4);
  PutLe(p + 0x018, config->ecid, 8);
  PutLe(p + 0x020, config->ram_size, 8);
  PutLe(p + 0x02c, 1, 4);
  PutLe(p + 0x030, 1, 4);
  PutLe(p + 0x038, config->random_seed, 4);
  mac[0] = config->mac_en0; mac[1] = config->mac_en1;
  mac[2] = config->mac_wifi0; mac[3] = config->mac_bt0;
  for (i = 0; i < 4; ++i)
    if (mac[i]) for (j = 0; j < 6; ++j) p[0x40 + i * 8 + j] = mac[i][j];
  PutLe(p + 0x100, 0, 4);
  PutString(p + 0x500, config->serial ? config->serial : "1234");
  PutString(p + 0x520, config->region ? config->region : "D/A");
  PutString(p + 0x540, config->model ? config->model : "VM0001");
  PutLe(p + 0x580, 1, 4);
  PutString(p + 0x584, config->soc ? config->soc : "Apple M1 (Virtual)");
  return 1;
}
