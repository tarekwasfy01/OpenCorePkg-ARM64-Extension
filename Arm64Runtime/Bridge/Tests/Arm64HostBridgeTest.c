/** @file
  Host-side tests for the ARM64 guest-to-host bridge request validator.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include "../Arm64HostBridge.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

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

typedef struct {
  UINT32  Calls;
} TEST_SERVICE_CONTEXT;

STATIC
EFI_STATUS
EFIAPI
TestServiceHandler (
  IN  VOID     *HandlerContext,
  IN  UINT16   Operation,
  IN  UINT32   RequestCode,
  IN  UINT16   BufferAccess,
  IN  VOID     *Buffer,
  IN  UINT32   BufferSize,
  OUT UINT32   *Transferred,
  OUT UINT32   *ResultCode
  )
{
  TEST_SERVICE_CONTEXT  *TestContext;

  TestContext = (TEST_SERVICE_CONTEXT *)HandlerContext;
  ++TestContext->Calls;
  *ResultCode = RequestCode;
  if ((Operation == Arm64HostBridgeOperationCall) && (BufferSize != 0)) {
    assert ((BufferAccess & ARM64_HOST_BRIDGE_BUFFER_HOST_READ) != 0);
    assert (Buffer != NULL);
  }

  *Transferred = BufferSize;
  return EFI_SUCCESS;
}

STATIC
VOID
StoreRequest (
  IN OUT UINT8                         *GuestRam,
  IN     UINT64                        Offset,
  IN     CONST ARM64_HOST_BRIDGE_REQUEST_V1  *Request
  )
{
  memcpy (GuestRam + Offset, Request, sizeof (*Request));
}

STATIC
ARM64_HOST_BRIDGE_RESPONSE_V1
LoadResponse (
  IN CONST UINT8  *GuestRam,
  IN UINT64       Offset
  )
{
  ARM64_HOST_BRIDGE_RESPONSE_V1  Response;

  memcpy (&Response, GuestRam + Offset, sizeof (Response));
  return Response;
}

STATIC
VOID
TestDispatch (
  VOID
  )
{
  UINT8                            GuestRam[8192];
  ARM64_HOST_BRIDGE_CONTEXT        Context;
  ARM64_HOST_BRIDGE_REQUEST_V1     Request;
  ARM64_HOST_BRIDGE_RESPONSE_V1    Response;
  TEST_SERVICE_CONTEXT             BlockContext;
  TEST_SERVICE_CONTEXT             NetworkContext;
  EFI_STATUS                       Status;
  UINT64                           X0;
  UINT32                           CallsBefore;

  memset (GuestRam, 0, sizeof (GuestRam));
  BlockContext.Calls = 0;
  NetworkContext.Calls = 0;
  assert (Arm64HostBridgeInitialize (&Context, GuestRam, sizeof (GuestRam)) == EFI_SUCCESS);
  assert (Arm64HostBridgeRegisterService (
            &Context,
            Arm64HostBridgeServiceBlock,
            TestServiceHandler,
            &BlockContext
            ) == EFI_SUCCESS);
  assert (Arm64HostBridgeRegisterService (
            &Context,
            Arm64HostBridgeServiceNetwork,
            TestServiceHandler,
            &NetworkContext
            ) == EFI_SUCCESS);
  assert (Arm64HostBridgeRegisterService (
            &Context,
            Arm64HostBridgeServiceBlock,
            TestServiceHandler,
            &BlockContext
            ) == EFI_ALREADY_STARTED);

  Request = MakeRequest (Arm64HostBridgeOperationDiscover, 0);
  StoreRequest (GuestRam, 128, &Request);
  Status = Arm64HostBridgeDispatch (&Context, 128, 256);
  Response = LoadResponse (GuestRam, 256);
  assert (Status == EFI_SUCCESS);
  assert (Response.ResultCode == (BIT0 | BIT1));

  Request = MakeRequest (Arm64HostBridgeOperationCall, Arm64HostBridgeServiceBlock);
  Request.BufferOffset = 1024;
  Request.BufferLength = 4;
  Request.BufferAccess = ARM64_HOST_BRIDGE_BUFFER_HOST_READ;
  memcpy (GuestRam + Request.BufferOffset, "ping", 4);
  StoreRequest (GuestRam, 128, &Request);
  Status = Arm64HostBridgeDispatch (&Context, 128, 256);
  Response = LoadResponse (GuestRam, 256);
  assert (Status == EFI_SUCCESS);
  assert (Response.RequestId == Request.RequestId);
  assert (Response.BufferLength == 4);
  assert (Response.ResultCode == Request.RequestCode);
  assert (BlockContext.Calls == 1);

  Request.BufferOffset = sizeof (GuestRam) - 2;
  Request.BufferLength = 8;
  StoreRequest (GuestRam, 128, &Request);
  CallsBefore = BlockContext.Calls;
  Status = Arm64HostBridgeDispatch (&Context, 128, 256);
  Response = LoadResponse (GuestRam, 256);
  assert (Status == EFI_BAD_BUFFER_SIZE);
  assert (Response.Status == EFI_BAD_BUFFER_SIZE);
  assert (BlockContext.Calls == CallsBefore);

  Request = MakeRequest (Arm64HostBridgeOperationOpen, Arm64HostBridgeServiceAudio);
  StoreRequest (GuestRam, 128, &Request);
  Status = Arm64HostBridgeDispatch (&Context, 128, 256);
  Response = LoadResponse (GuestRam, 256);
  assert (Status == EFI_NOT_FOUND);
  assert (Response.Status == EFI_NOT_FOUND);

  Request = MakeRequest (Arm64HostBridgeOperationDiscover, 0);
  StoreRequest (GuestRam, 256, &Request);
  Status = Arm64HostBridgeDispatch (&Context, 256, 256);
  assert (Status == EFI_BAD_BUFFER_SIZE);

  Request = MakeRequest (Arm64HostBridgeOperationDiscover, 0);
  StoreRequest (GuestRam, 128, &Request);
  X0 = 128;
  Status = Arm64HostBridgeHandleHvc (
             &Context,
             ARM64_HOST_BRIDGE_HVC_IMMEDIATE,
             &X0,
             256
             );
  assert (Status == EFI_SUCCESS);
  assert (X0 == (UINT64)EFI_SUCCESS);

  X0 = 128;
  Status = Arm64HostBridgeHandleHvc (&Context, 0, &X0, 256);
  assert (Status == EFI_UNSUPPORTED);
  assert (X0 == 128);

  X0 = 128;
  Status = Arm64HostBridgeHandleException (
             &Context,
             ((UINT64)ARM64_HOST_BRIDGE_ESR_EC_HVC64 << ARM64_HOST_BRIDGE_ESR_EC_SHIFT) |
             ARM64_HOST_BRIDGE_HVC_IMMEDIATE,
             &X0,
             256
             );
  assert (Status == EFI_SUCCESS);
  assert (X0 == (UINT64)EFI_SUCCESS);

  X0 = 128;
  Status = Arm64HostBridgeHandleException (&Context, 0, &X0, 256);
  assert (Status == EFI_UNSUPPORTED);
  assert (X0 == 128);
  puts ("PASS ARM64 host bridge dispatch (18 checks)");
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
  TestDispatch ();
  return 0;
}
