/* Polling PL011 UART model. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OC_PL011_H
#define OC_PL011_H
#include "Bus.h"
typedef struct {
  uint32_t rsr, ilpr, ibrd, fbrd, lcr, cr, ifls, imsc, ris, dmacr;
  void (*output)(void *context, uint8_t byte);
  void *context;
} OcPl011;
void OcPl011Init(OcPl011 *uart);
int OcPl011Access(void *context, uint64_t offset, unsigned size, int write, uint64_t *value);
#endif
