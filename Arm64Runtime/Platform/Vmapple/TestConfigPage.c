/* Host layout regression for VMApple config RAM. SPDX-License-Identifier: GPL-2.0-or-later */
#include "ConfigPage.h"
#include <assert.h>
#include <string.h>

int
main(void)
{
  static uint8_t page[OC_VMAPPLE_CONFIG_SIZE];
  const uint8_t mac[6] = { 2, 3, 4, 5, 6, 7 };
  OcVmappleConfig cfg = { 0x123456789abcdef0ULL, 0x100000000ULL, 1, 0x12345678,
                          "serial", "region", "model", "soc", mac, NULL, NULL, NULL };
  memset(page, 0xff, sizeof(page));
  assert(OcVmappleConfigInit(page, sizeof(page), &cfg));
  assert(page[0] == 2 && page[4] == 1 && page[0x10] == 0x20);
  assert(page[0x18] == 0xf0 && page[0x1f] == 0x12);
  assert(page[0x24] == 1 && page[0x38] == 0x78 && page[0x3b] == 0x12);
  assert(!memcmp(page + 0x40, mac, 6) && page[0x46] == 0);
  assert(!strcmp((char *)page + 0x500, "serial"));
  assert(!strcmp((char *)page + 0x520, "region"));
  assert(!strcmp((char *)page + 0x540, "model"));
  assert(page[0x580] == 1 && !strcmp((char *)page + 0x584, "soc"));
  cfg.cpu_count = 2;
  assert(!OcVmappleConfigInit(page, sizeof(page), &cfg));
  cfg.cpu_count = 1; cfg.model = "01234567890123456789012345678901";
  assert(!OcVmappleConfigInit(page, sizeof(page), &cfg));
  assert(!OcVmappleConfigInit(page, 4, &cfg));
  return 0;
}
