/* VMApple block interface. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OC_BDIF_H
#define OC_BDIF_H
#include "Bus.h"
typedef struct {
  /* Return a host span only if the entire DMA range is ordinary guest RAM. */
  void *(*resolve)(void *context, uint64_t address, size_t length);
  /* Read exactly length bytes from the selected disk. Return 1 on success. */
  int (*read_disk)(void *context, unsigned disk, uint64_t offset, void *buffer, size_t length);
  void *context;
} OcBdif;
int OcBdifAccess(void *context, uint64_t offset, unsigned size, int write, uint64_t *value);
#endif
