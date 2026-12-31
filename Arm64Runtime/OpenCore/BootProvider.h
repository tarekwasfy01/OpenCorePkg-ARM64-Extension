/** @file
  OpenCore integration entry point for the optional ARM64 boot provider.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#ifndef OC_ARM64_BOOT_PROVIDER_H
#define OC_ARM64_BOOT_PROVIDER_H

#include <Uefi.h>

/** Install the provider when built with ARM64 QEMU TCG support. */
EFI_STATUS
OcArm64InstallBootProvider (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  );

#endif
