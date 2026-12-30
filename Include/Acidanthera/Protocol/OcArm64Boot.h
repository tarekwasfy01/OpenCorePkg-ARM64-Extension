/** @file
  SPDX-License-Identifier: BSD-3-Clause
**/

#ifndef OC_ARM64_BOOT_PROTOCOL_H
#define OC_ARM64_BOOT_PROTOCOL_H

#include <Uefi.h>
#include <Protocol/DevicePath.h>

#define OC_ARM64_BOOT_REVISION  1U
#define OC_ARM64_BOOT_GUID \
  { 0xaaed6455, 0x0128, 0x4017, { 0x88, 0x16, 0x10, 0x71, 0xed, 0xa2, 0x08, 0x6f } }

typedef struct OC_ARM64_BOOT_PROTOCOL OC_ARM64_BOOT_PROTOCOL;

typedef EFI_STATUS (EFIAPI *OC_ARM64_BOOT_START)(
  IN OC_ARM64_BOOT_PROTOCOL       *This,
  IN EFI_HANDLE                   ParentHandle,
  IN CONST EFI_DEVICE_PATH_PROTOCOL *DevicePath,
  IN CONST CHAR8                  *BootArguments OPTIONAL
  );

struct OC_ARM64_BOOT_PROTOCOL {
  UINT32                Revision;
  UINT32                Size;
  OC_ARM64_BOOT_START   Start;
};

#endif
