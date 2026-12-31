/* Host tests for VMApple BDIF DMA. SPDX-License-Identifier: GPL-2.0-or-later */
#include "Bdif.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static uint8_t ram[4096];
static void *resolve(void *ctx, uint64_t address, size_t length) {
  (void)ctx;
  if (address > sizeof(ram) || length > sizeof(ram) - address) return NULL;
  return ram + address;
}
static int read_disk(void *ctx, unsigned disk, uint64_t offset, void *buffer, size_t length) {
  (void)ctx;
  if (disk != 1 || offset != 512 || length != 16) return 0;
  memset(buffer, 0x5a, length);
  return 1;
}
static void put(uint8_t *p, uint64_t v, unsigned n) {
  while (n--) { *p++ = (uint8_t)v; v >>= 8; }
}
int main(void) {
  OcBdif dev = {resolve, read_disk, NULL};
  uint64_t value = 0;
  assert(OcBdifAccess(&dev, 0x10420, 4, 0, &value) && value == 0x10000);
  put(ram+0x100, 0x200, 8); put(ram+0x108, 16, 4);
  put(ram+0x110, 0x300, 8); put(ram+0x118, 16, 4);
  put(ram+0x11c, 0x30001, 4); put(ram+0x120, 0x400, 8);
  put(ram+0x208, 1, 4);
  value = 0x100;
  assert(OcBdifAccess(&dev, 0x10408, 8, 1, &value));
  assert(ram[0x400] == 0 && ram[0x300] == 0x5a);
  put(ram+0x110, 4090, 8);
  assert(OcBdifAccess(&dev, 0x10408, 8, 1, &value));
  assert(ram[0x400] == 1);
  puts("PASS BDIF DMA read and invalid span");
  return 0;
}
