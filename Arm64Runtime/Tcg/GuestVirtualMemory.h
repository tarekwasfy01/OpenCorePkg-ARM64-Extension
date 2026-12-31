/** @file
  Checked EL1 stage-1 virtual spans backed by the runtime's guest RAM.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#ifndef OC_GUEST_VIRTUAL_MEMORY_H
#define OC_GUEST_VIRTUAL_MEMORY_H
#include "Arm64TcgRuntime.h"
#include "Mmu/Stage1.h"

/* Translate a single address even when its physical destination is MMIO. */
EFI_STATUS
EFIAPI
Arm64TcgTranslateAddress (
  IN CONST ARM64_TCG_RUNTIME_CONFIG *Memory,
  IN CONST OcS1Config                *Translation,
  IN UINT64                          Address,
  IN OcS1Access                      Access,
  OUT OcS1Result                     *Result
  );

/* A successful span must fit within one stage-1 leaf and physical RAM.
 * Translation faults are returned in Result. The caller must implement
 * architectural exception delivery and split accesses at leaf boundaries. */
EFI_STATUS
EFIAPI
Arm64TcgResolveVirtualSpan (
  IN  CONST ARM64_TCG_RUNTIME_CONFIG  *Memory,
  IN  CONST OcS1Config                 *Translation,
  IN  UINT64                          Address,
  IN  UINTN                           Length,
  IN  OcS1Access                      Access,
  OUT VOID                            **HostAddress,
  OUT OcS1Result                     *Result
  );
#endif
