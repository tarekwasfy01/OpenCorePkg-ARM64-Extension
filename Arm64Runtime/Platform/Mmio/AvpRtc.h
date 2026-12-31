/* VMApple RTC registers. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OC_AVP_RTC_H
#define OC_AVP_RTC_H
#include "Bus.h"
typedef struct {
  uint64_t (*microseconds)(void *context);
  void *context;
  uint64_t reg18, reg20;
} OcAvpRtc;
int OcAvpRtcAccess(void *context, uint64_t offset, unsigned size, int write, uint64_t *value);
#endif
