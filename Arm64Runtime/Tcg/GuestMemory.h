/** @file
  Checked access to the flat guest RAM window.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#ifndef ARM64_TCG_GUEST_MEMORY_H
#define ARM64_TCG_GUEST_MEMORY_H

#include "Arm64TcgRuntime.h"

/** Resolve a guest physical span. Zero-length accesses are rejected. **/
EFI_STATUS
EFIAPI
Arm64TcgResolveSpan (
  IN  CONST ARM64_TCG_RUNTIME_CONFIG  *Config,
  IN  UINT64                           Address,
  IN  UINTN                            Length,
  OUT VOID                             **HostAddress
  );

#endif
