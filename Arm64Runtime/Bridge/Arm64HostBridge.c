/** @file
  Validation for the versioned ARM64 guest-to-host device bridge.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include "Arm64HostBridge.h"

STATIC
BOOLEAN
InternalIsKnownService (
  IN UINT32  Service
  )
{
  return (Service >= Arm64HostBridgeServiceBlock) &&
         (Service <= Arm64HostBridgeServiceDisplay);
}

STATIC
BOOLEAN
InternalHasNoBuffer (
  IN CONST ARM64_HOST_BRIDGE_REQUEST_V1  *Request
  )
{
  return (Request->BufferOffset == 0) &&
         (Request->BufferLength == 0) &&
         (Request->BufferAccess == 0);
}

EFI_STATUS
EFIAPI
Arm64HostBridgeValidateGuestSpan (
  IN UINT64  GuestRamSize,
  IN UINT64  Offset,
  IN UINT64  Length
  )
{
  if ((Length == 0) || (Offset > GuestRamSize) || (Length > (GuestRamSize - Offset))) {
    return EFI_BAD_BUFFER_SIZE;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64HostBridgeValidateRequest (
  IN  CONST ARM64_HOST_BRIDGE_REQUEST_V1  *Request,
  IN  UINTN                                AvailableBytes,
  IN  UINT64                               GuestRamSize,
  OUT UINT64                               *BufferOffset
  )
{
  if ((Request == NULL) || (BufferOffset == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *BufferOffset = 0;
  if (AvailableBytes < sizeof (*Request)) {
    return EFI_BAD_BUFFER_SIZE;
  }

  if ((Request->Signature != ARM64_HOST_BRIDGE_SIGNATURE) ||
      (Request->Version != ARM64_HOST_BRIDGE_VERSION) ||
      (Request->HeaderSize != sizeof (*Request)) ||
      (Request->TotalSize != sizeof (*Request)) ||
      (Request->RequestId == 0) ||
      (Request->Reserved != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  switch (Request->Operation) {
    case Arm64HostBridgeOperationDiscover:
      if (((Request->Service != 0) && !InternalIsKnownService (Request->Service)) ||
          (Request->RequestCode != 0) || !InternalHasNoBuffer (Request)) {
        return EFI_INVALID_PARAMETER;
      }
      return EFI_SUCCESS;

    case Arm64HostBridgeOperationOpen:
    case Arm64HostBridgeOperationClose:
      if (!InternalIsKnownService (Request->Service) ||
          (Request->RequestCode != 0) || !InternalHasNoBuffer (Request)) {
        return EFI_INVALID_PARAMETER;
      }
      return EFI_SUCCESS;

    case Arm64HostBridgeOperationCall:
      if (!InternalIsKnownService (Request->Service) ||
          (Request->RequestCode == 0) ||
          ((Request->BufferAccess & ~ARM64_HOST_BRIDGE_BUFFER_MASK) != 0)) {
        return EFI_INVALID_PARAMETER;
      }

      if (Request->BufferLength == 0) {
        return ((Request->BufferOffset == 0) && (Request->BufferAccess == 0))
               ? EFI_SUCCESS
               : EFI_INVALID_PARAMETER;
      }

      if ((Request->BufferAccess == 0) ||
          (Request->BufferLength > ARM64_HOST_BRIDGE_MAX_BUFFER) ||
          EFI_ERROR (Arm64HostBridgeValidateGuestSpan (
                       GuestRamSize,
                       Request->BufferOffset,
                       Request->BufferLength
                       ))) {
        return EFI_BAD_BUFFER_SIZE;
      }

      *BufferOffset = Request->BufferOffset;
      return EFI_SUCCESS;

    default:
      return EFI_UNSUPPORTED;
  }
}
