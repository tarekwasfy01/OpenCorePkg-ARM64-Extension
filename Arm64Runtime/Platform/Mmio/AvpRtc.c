/* VMApple RTC register behavior described by steelbrain/ambrosia/docs/machine.md.
 * The caller supplies a monotonic guest clock in microseconds.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "AvpRtc.h"
int OcAvpRtcAccess(void *context, uint64_t offset, unsigned size, int write, uint64_t *value) {
  OcAvpRtc *rtc = context;
  if (!rtc || !value || (size != 4 && size != 8) || (offset & (size - 1))) return 0;
  if (write) {
    if (offset == 0x18) rtc->reg18 = *value;
    if (offset == 0x20) rtc->reg20 = *value;
    return 1;
  }
  switch (offset) {
    case 0: *value = rtc->microseconds ? rtc->microseconds(rtc->context) : 0; break;
    case 0x18: *value = rtc->reg18; break;
    case 0x20: *value = rtc->reg20; break;
    case 0x40: *value = 0xf001; break;
    default: *value = 0; break;
  }
  if (size == 4) *value &= 0xffffffff;
  return 1;
}
