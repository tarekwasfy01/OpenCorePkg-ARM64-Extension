/*
 * The scalar probe does not support runtime helpers. Retain the upstream
 * helper name list for linking, and make any accidental call fail immediately.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "tcg/tcg.h"
#include "tcg/helper-info.h"

static void OcUnavailableHelper(void) { __builtin_trap(); }
#define OC_HELPER(NAME) TCGHelperInfo helper_info_##NAME = { \
    .func = OcUnavailableHelper, .name = #NAME \
};
#define DEF_HELPER_FLAGS_0(N, ...) OC_HELPER(N)
#define DEF_HELPER_FLAGS_1(N, ...) OC_HELPER(N)
#define DEF_HELPER_FLAGS_2(N, ...) OC_HELPER(N)
#define DEF_HELPER_FLAGS_3(N, ...) OC_HELPER(N)
#define DEF_HELPER_FLAGS_4(N, ...) OC_HELPER(N)
#define DEF_HELPER_FLAGS_5(N, ...) OC_HELPER(N)
#define DEF_HELPER_FLAGS_6(N, ...) OC_HELPER(N)
#define DEF_HELPER_FLAGS_7(N, ...) OC_HELPER(N)
#include "accel/tcg/tcg-runtime.h"
