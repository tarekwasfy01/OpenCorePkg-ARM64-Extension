/* OpenCore VMApple boot integration. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OC_VMAPPLE_BOOT_H
#define OC_VMAPPLE_BOOT_H
#include <Uefi.h>
#include "../../Include/Acidanthera/Protocol/OcArm64Boot.h"

EFI_STATUS
OcArm64ReadAuthenticatedImage(CONST EFI_DEVICE_PATH_PROTOCOL *path, VOID **buffer, UINTN *size);

EFI_STATUS
OcArm64StartVmapple(EFI_SYSTEM_TABLE *system, EFI_HANDLE image,
                    CONST EFI_DEVICE_PATH_PROTOCOL *selected,
                    CONST OC_ARM64_VMAPPLE_OPTIONS *options);
#endif
