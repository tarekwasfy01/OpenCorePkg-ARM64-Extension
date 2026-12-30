/** @file
  Host-side tests for the ARM64 guest-to-host bridge request validator.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include "../Arm64HostBridge.h"

#include <assert.h>
#include <stdio.h>

STATIC
ARM64_HOST_BRIDGE_REQUEST_V1
MakeRequest (
  IN UINT16  Operation,
  IN UINT32  Service
  )
{
  ARM64_HOST_BRIDGE_REQUEST_V1  Request;

  Request          = (ARM64_HOST_BRIDGE_REQUEST_V1){ 0 };
  Request.Signature   = ARM64_HOST_BRIDGE_SIGNATURE;
  Request.Version     = ARM64_HOST_BRIDGE_VERSION;
  Request.HeaderSize  = sizeof (Request);
  Request.TotalSize   = sizeof (Request);
  Request.Operation   = Operation;
  Request.Service     = Service;
  Request.RequestCode = (Operation == Arm64HostBridgeOperationCall) ? 1 : 0;
  Request.RequestId   = 7;
  return Request;
}

STATIC
VOID
ExpectStatus (
  IN ARM64_HOST_BRIDGE_REQUEST_V1  *Request,
  IN UINTN                          AvailableBytes,
  IN UINT64                         GuestRamSize,
  IN EFI_STATUS                     ExpectedStatus
  )
{
  UINT64      BufferOffset;
  EFI_STATUS  Status;

  BufferOffset = MAX_UINT64;
  Status       = Arm64HostBridgeValidateRequest (
                   Request,
                   AvailableBytes,
                   GuestRamSize,
                   &BufferOffset
                   );
  assert (Status == ExpectedStatus);
}

int
main (
  void
  )
{
  ARM64_HOST_BRIDGE_REQUEST_V1  Request;
  UINT64                         BufferOffset;
  EFI_STATUS                     Status;

  Request = MakeRequest (
              Arm64HostBridgeOperationCall,
              Arm64HostBridgeServiceBlock
              );
  Request.BufferOffset = 4096;
  Request.BufferLength = 1024;
  Request.BufferAccess = ARM64_HOST_BRIDGE_BUFFER_HOST_READ;
  BufferOffset = MAX_UINT64;
  Status = Arm64HostBridgeValidateRequest (&Request, sizeof (Request), 8192, &BufferOffset);
  assert (Status == EFI_SUCCESS);
  assert (BufferOffset == 4096);

  Request = MakeRequest (
              Arm64HostBridgeOperationDiscover,
              0
              );
  ExpectStatus (&Request, sizeof (Request), 8192, EFI_SUCCESS);
  ExpectStatus (&Request, sizeof (Request) - 1, 8192, EFI_BAD_BUFFER_SIZE);

  Request.Signature ^= 1;
  ExpectStatus (&Request, sizeof (Request), 8192, EFI_INVALID_PARAMETER);

  Request = MakeRequest (
              Arm64HostBridgeOperationCall,
              Arm64HostBridgeServiceBlock
              );
  Request.BufferOffset = 8190;
  Request.BufferLength = 8;
  Request.BufferAccess = ARM64_HOST_BRIDGE_BUFFER_HOST_WRITE;
  ExpectStatus (&Request, sizeof (Request), 8192, EFI_BAD_BUFFER_SIZE);

  Request.BufferOffset = 0;
  Request.BufferLength = ARM64_HOST_BRIDGE_MAX_BUFFER + 1;
  ExpectStatus (&Request, sizeof (Request), 4U * 1024U * 1024U, EFI_BAD_BUFFER_SIZE);

  Request.BufferLength = 1;
  Request.BufferAccess = 0x8000;
  ExpectStatus (&Request, sizeof (Request), 8192, EFI_INVALID_PARAMETER);

  Request = MakeRequest (
              Arm64HostBridgeOperationOpen,
              Arm64HostBridgeServiceDisplay + 1
              );
  ExpectStatus (&Request, sizeof (Request), 8192, EFI_INVALID_PARAMETER);

  Request = MakeRequest (
              Arm64HostBridgeOperationCall,
              Arm64HostBridgeServiceNetwork
              );
  Request.RequestCode = 0;
  ExpectStatus (&Request, sizeof (Request), 8192, EFI_INVALID_PARAMETER);

  Request = MakeRequest (
              Arm64HostBridgeOperationCall,
              Arm64HostBridgeServiceUsb
              );
  Request.BufferLength = 0;
  Request.BufferAccess = ARM64_HOST_BRIDGE_BUFFER_HOST_READ;
  ExpectStatus (&Request, sizeof (Request), 8192, EFI_INVALID_PARAMETER);

  Request = MakeRequest (
              Arm64HostBridgeOperationCall,
              Arm64HostBridgeServiceAudio
              );
  Request.BufferOffset = MAX_UINT64 - 2;
  Request.BufferLength = 16;
  Request.BufferAccess = ARM64_HOST_BRIDGE_BUFFER_HOST_READ;
  ExpectStatus (&Request, sizeof (Request), MAX_UINT64, EFI_BAD_BUFFER_SIZE);

  assert (Arm64HostBridgeValidateGuestSpan (8192, 0, 1) == EFI_SUCCESS);
  assert (Arm64HostBridgeValidateGuestSpan (8192, 8191, 1) == EFI_SUCCESS);
  assert (Arm64HostBridgeValidateGuestSpan (8192, 8191, 2) == EFI_BAD_BUFFER_SIZE);
  assert (Arm64HostBridgeValidateGuestSpan (8192, 0, 0) == EFI_BAD_BUFFER_SIZE);

  puts ("PASS ARM64 host bridge validation (15 checks)");
  return 0;
}
