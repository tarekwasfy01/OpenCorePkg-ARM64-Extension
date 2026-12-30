/** @file
  SPDX-License-Identifier: BSD-3-Clause
**/

#ifndef OC_ARM64_FIRMWARE_POLICY_H
#define OC_ARM64_FIRMWARE_POLICY_H

#include <Uefi.h>
#include <Guid/GlobalVariable.h>

//
// A native EFI loader can reject a foreign machine type before authenticating
// the image. Until the ARM64 provider implements firmware image authorization,
// an unsupported native image cannot be used to enter that provider with
// UEFI Secure Boot active or with unknown Secure Boot state.
//
STATIC
EFI_STATUS
OcCheckArm64FirmwarePolicy (
  IN EFI_RUNTIME_SERVICES  *Services,
  IN EFI_GUID              *GlobalVariableGuid
  )
{
  UINT8       SecureBoot;
  UINTN       Size;
  EFI_STATUS  Status;

  Size   = sizeof (SecureBoot);
  Status = Services->GetVariable (
                  EFI_SECURE_BOOT_MODE_NAME,
                  GlobalVariableGuid,
                  NULL,
                  &Size,
                  &SecureBoot
                  );
  if (EFI_ERROR (Status) || (Size != sizeof (SecureBoot)) || (SecureBoot != 0)) {
    return EFI_SECURITY_VIOLATION;
  }

  return EFI_SUCCESS;
}

#endif
