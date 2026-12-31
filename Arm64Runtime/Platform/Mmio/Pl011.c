/* Polling PL011 registers, based on QEMU hw/char/pl011.c.
 * RX input, timed FIFOs and interrupt delivery are not implemented.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Pl011.h"
void OcPl011Init(OcPl011 *uart) {
  *uart = (OcPl011){0};
  uart->cr = 0x300;
  uart->ifls = 0x12;
}
int OcPl011Access(void *context, uint64_t offset, unsigned size, int write, uint64_t *value) {
  static const uint8_t id[8] = {0x11,0x10,0x14,0,0x0d,0xf0,0x05,0xb1};
  OcPl011 *u = context;
  uint32_t v;
  if (!u || !value || (size != 1 && size != 2 && size != 4) || (offset & (size - 1))) return 0;
  v = (uint32_t)*value;
  if (write) {
    switch (offset >> 2) {
      case 0: if (u->output) u->output(u->context, (uint8_t)v); u->ris |= 0x20; break;
      case 1: u->rsr = 0; break;
      case 8: u->ilpr = v; break;
      case 9: u->ibrd = v & 0xffff; break;
      case 10: u->fbrd = v & 0x3f; break;
      case 11: u->lcr = v; break;
      case 12: u->cr = v; break;
      case 13: u->ifls = v; break;
      case 14: u->imsc = v; break;
      case 17: u->ris &= ~v; break;
      case 18: u->dmacr = v; break;
    }
  } else {
    v = 0;
    switch (offset >> 2) {
      case 1: v = u->rsr; break;
      case 6: v = 0x90; break;
      case 8: v = u->ilpr; break;
      case 9: v = u->ibrd; break;
      case 10: v = u->fbrd; break;
      case 11: v = u->lcr; break;
      case 12: v = u->cr; break;
      case 13: v = u->ifls; break;
      case 14: v = u->imsc; break;
      case 15: v = u->ris; break;
      case 16: v = u->ris & u->imsc; break;
      case 18: v = u->dmacr; break;
      default:
        if ((offset >> 2) >= 0x3f8 && (offset >> 2) <= 0x3ff)
          v = id[(offset >> 2) - 0x3f8];
    }
    *value = v;
  }
  return 1;
}
