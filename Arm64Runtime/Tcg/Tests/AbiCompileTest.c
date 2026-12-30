/** @file
  Compile-time checks for the first TCG host/guest ABI.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include "../Arm64TcgRuntime.h"

STATIC_ASSERT (sizeof (ARM64_TCG_CPU_STATE) == 272, "ARM64 CPU state layout changed");
STATIC_ASSERT (sizeof (ARM64_TCG_EXIT) == 32, "ARM64 exit layout changed");
STATIC_ASSERT (Arm64TcgExitBlockComplete == 0, "Exit ABI values changed");

UINTN
Arm64TcgAbiCompileTest (
  VOID
  )
{
  return sizeof (ARM64_TCG_RUNTIME_CONFIG) + ARM64_TCG_DEFAULT_BLOCK_LIMIT;
}
