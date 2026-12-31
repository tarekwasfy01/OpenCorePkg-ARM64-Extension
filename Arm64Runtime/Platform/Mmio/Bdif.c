/* VMApple BDIF protocol, based on QEMU hw/vmapple/bdif.c.
 * Only synchronous reads are supported. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Bdif.h"

static uint32_t Le32(const uint8_t *p) {
  return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static uint64_t Le64(const uint8_t *p) {
  return Le32(p) | (uint64_t)Le32(p+4)<<32;
}
static void Command(OcBdif *dev, unsigned disk, uint64_t address) {
  uint8_t *req, *sector, *result, *data;
  uint64_t offset;
  uint32_t length;
  if (!dev->resolve) return;
  req = dev->resolve(dev->context, address, 48);
  if (!req) return;
  /* Resolve status first so malformed commands can still report failure. */
  result = dev->resolve(dev->context, Le64(req+32), 1);
  if (!result) return;
  *result = 1;
  if (Le32(req+8) != 16 || Le32(req+28) != 0x30001 || !dev->read_disk) return;
  sector = dev->resolve(dev->context, Le64(req), 16);
  if (!sector) return;
  offset = (uint64_t)Le32(sector+8) * 512;
  length = Le32(req+24);
  if (!length || length > 128U*1024U*1024U) return;
  data = dev->resolve(dev->context, Le64(req+16), length);
  if (data && dev->read_disk(dev->context, disk, offset, data, length)) *result = 0;
}
int OcBdifAccess(void *context, uint64_t offset, unsigned size, int write, uint64_t *value) {
  OcBdif *dev = context;
  unsigned id = (unsigned)(offset & 0x1f0000);
  unsigned reg = (unsigned)(offset & 0xffff);
  if (!dev || !value || !size || size > 8 || (offset & (size-1))) return 0;
  if (write) {
    if (reg == 0x408 && (id == 0 || id == 0x10000)) Command(dev, id != 0, *value);
    return 1;
  }
  switch (reg) {
    case 0: *value = 1; break;
    case 4: *value = 2; break;
    case 8: *value = 0x420; break;
    case 0x10: *value = 1; break;
    case 0x400: *value = 1; break;
    case 0x434: *value = 0; break;
    case 0x420: *value = id == 0 ? 0x8000000 : id == 0x10000 ? 0x10000 : UINT64_MAX; break;
    default: *value = UINT64_MAX; break;
  }
  return 1;
}
