/** @file
  EFI application exercising the host bridge dispatcher under OVMF.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include <Uefi.h>

#include "../Arm64HostBridge.h"

#define TEST_GUEST_RAM_SIZE  8192U
#define TEST_REQUEST_OFFSET  128U
#define TEST_RESPONSE_OFFSET 256U
#define TEST_BUFFER_OFFSET   1024U

STATIC UINT8                   mGuestRam[TEST_GUEST_RAM_SIZE];
STATIC ARM64_HOST_BRIDGE_CONTEXT mBridge;

STATIC
EFI_STATUS
EFIAPI
TestBlockService (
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
  CONST UINT8  *Bytes;

  (VOID)HandlerContext;
  if ((Operation != Arm64HostBridgeOperationCall) ||
      (RequestCode != 0x100U) ||
      (BufferAccess != ARM64_HOST_BRIDGE_BUFFER_HOST_READ) ||
      (BufferSize != 4) || (Buffer == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Bytes = (CONST UINT8 *)Buffer;
  if ((Bytes[0] != 'p') || (Bytes[1] != 'i') || (Bytes[2] != 'n') || (Bytes[3] != 'g')) {
    return EFI_CRC_ERROR;
  }

  *Transferred = BufferSize;
  *ResultCode  = 0xBEEF;
  return EFI_SUCCESS;
}

STATIC
VOID
CopyBytes (
  OUT VOID        *Destination,
  IN  CONST VOID  *Source,
  IN  UINTN        Size
  )
{
  UINT8        *DestinationBytes;
  CONST UINT8  *SourceBytes;
  UINTN        Index;

  DestinationBytes = (UINT8 *)Destination;
  SourceBytes      = (CONST UINT8 *)Source;
  for (Index = 0; Index < Size; ++Index) {
    DestinationBytes[Index] = SourceBytes[Index];
  }
}

STATIC
EFI_STATUS
WriteMarker (
  IN EFI_SYSTEM_TABLE  *SystemTable,
  IN CONST CHAR16      *Marker
  )
{
  return SystemTable->ConOut->OutputString (SystemTable->ConOut, (CHAR16 *)Marker);
}

EFI_STATUS
EFIAPI
EfiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  ARM64_HOST_BRIDGE_REQUEST_V1   Request;
  ARM64_HOST_BRIDGE_RESPONSE_V1  Response;
  UINT64                         X0;
  EFI_STATUS                     Status;

  (VOID)ImageHandle;
  Status = Arm64HostBridgeInitialize (&mBridge, mGuestRam, sizeof (mGuestRam));
  if (EFI_ERROR (Status)) {
    WriteMarker (SystemTable, L"FAIL bridge init\r\n");
    return Status;
  }

  Status = Arm64HostBridgeRegisterService (
             &mBridge,
             Arm64HostBridgeServiceBlock,
             TestBlockService,
             NULL
             );
  if (EFI_ERROR (Status)) {
    WriteMarker (SystemTable, L"FAIL service registration\r\n");
    return Status;
  }

  Request = (ARM64_HOST_BRIDGE_REQUEST_V1){ 0 };
  Request.Signature   = ARM64_HOST_BRIDGE_SIGNATURE;
  Request.Version     = ARM64_HOST_BRIDGE_VERSION;
  Request.HeaderSize  = sizeof (Request);
  Request.TotalSize   = sizeof (Request);
  Request.Operation   = Arm64HostBridgeOperationCall;
  Request.BufferAccess = ARM64_HOST_BRIDGE_BUFFER_HOST_READ;
  Request.Service     = Arm64HostBridgeServiceBlock;
  Request.RequestCode = 0x100U;
  Request.RequestId   = 1;
  Request.BufferOffset = TEST_BUFFER_OFFSET;
  Request.BufferLength = 4;

  CopyBytes (mGuestRam + TEST_BUFFER_OFFSET, "ping", 4);
  CopyBytes (mGuestRam + TEST_REQUEST_OFFSET, &Request, sizeof (Request));

  X0 = TEST_REQUEST_OFFSET;
  Status = Arm64HostBridgeHandleException (
             &mBridge,
             ((UINT64)ARM64_HOST_BRIDGE_ESR_EC_HVC64 << ARM64_HOST_BRIDGE_ESR_EC_SHIFT) |
             ARM64_HOST_BRIDGE_HVC_IMMEDIATE,
             &X0,
             TEST_RESPONSE_OFFSET
             );
  if (EFI_ERROR (Status) || (X0 != (UINT64)EFI_SUCCESS)) {
    WriteMarker (SystemTable, L"FAIL HVC dispatch\r\n");
    return EFI_DEVICE_ERROR;
  }

  CopyBytes (&Response, mGuestRam + TEST_RESPONSE_OFFSET, sizeof (Response));
  if ((Response.Signature != ARM64_HOST_BRIDGE_SIGNATURE) ||
      (Response.RequestId != Request.RequestId) ||
      (Response.Status != EFI_SUCCESS) ||
      (Response.ResultCode != 0xBEEF) ||
      (Response.BufferLength != 4)) {
    WriteMarker (SystemTable, L"FAIL HVC response\r\n");
    return EFI_DEVICE_ERROR;
  }

  WriteMarker (SystemTable, L"PASS ARM64 bridge EFI test\r\n");
  return EFI_SUCCESS;
}
