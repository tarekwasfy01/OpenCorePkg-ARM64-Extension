/** @file
  EFI-owned page lifecycle for a future x86-64 TCG JIT code cache.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#ifndef ARM64_X64_JIT_CODE_PAGES_H
#define ARM64_X64_JIT_CODE_PAGES_H

#include <Uefi.h>
#include <Protocol/MemoryAttribute.h>

typedef struct {
  EFI_MEMORY_ATTRIBUTE_PROTOCOL  *Attributes;
  EFI_PHYSICAL_ADDRESS           Base;
  UINTN                          PageCount;
} ARM64_X64_JIT_CODE_PAGES;

/**
  Allocate pages in a writable, non-executable state for generated host code.

  @param[in]  Services  Active boot services table.
  @param[out] Code      Zero-initialized page descriptor.
  @param[in]  PageCount Number of pages to allocate.

  @retval EFI_SUCCESS           Pages are allocated writable and non-executable.
  @retval EFI_INVALID_PARAMETER Invalid argument or page-count overflow.
  @retval EFI_UNSUPPORTED       The firmware cannot provide the requested attributes.
**/
EFI_STATUS
EFIAPI
Arm64X64JitCodePagesAllocate (
  IN  EFI_BOOT_SERVICES       *Services,
  OUT ARM64_X64_JIT_CODE_PAGES *Code,
  IN  UINTN                    PageCount
  );

/**
  Change allocated pages to read-only and executable.

  @param[in,out] Code  Allocated code pages.

  @retval EFI_SUCCESS           Pages are read-only and executable.
  @retval EFI_INVALID_PARAMETER Invalid or empty page descriptor.
**/
EFI_STATUS
EFIAPI
Arm64X64JitCodePagesMakeExecutable (
  IN OUT ARM64_X64_JIT_CODE_PAGES  *Code
  );

/**
  Change allocated pages to writable and non-executable.

  @param[in,out] Code  Allocated code pages.

  @retval EFI_SUCCESS           Pages are writable and non-executable.
  @retval EFI_INVALID_PARAMETER Invalid or empty page descriptor.
**/
EFI_STATUS
EFIAPI
Arm64X64JitCodePagesMakeWritable (
  IN OUT ARM64_X64_JIT_CODE_PAGES  *Code
  );

/**
  Return the pages to boot services after first making them writable.

  @param[in]     Services Active boot services table.
  @param[in,out] Code     Allocated code pages.

  @retval EFI_SUCCESS           Pages are released.
  @retval EFI_INVALID_PARAMETER Invalid argument.
**/
EFI_STATUS
EFIAPI
Arm64X64JitCodePagesFree (
  IN     EFI_BOOT_SERVICES        *Services,
  IN OUT ARM64_X64_JIT_CODE_PAGES *Code
  );

#endif
