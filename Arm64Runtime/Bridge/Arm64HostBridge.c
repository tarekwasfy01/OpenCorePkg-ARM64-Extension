/** @file
  Validation and dispatch for the ARM64 guest-to-host device bridge.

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

STATIC
VOID
InternalCopyBytes (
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
BOOLEAN
InternalSpansOverlap (
  IN UINT64  FirstOffset,
  IN UINT64  FirstLength,
  IN UINT64  SecondOffset,
  IN UINT64  SecondLength
  )
{
  return (FirstOffset < (SecondOffset + SecondLength)) &&
         (SecondOffset < (FirstOffset + FirstLength));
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

EFI_STATUS
EFIAPI
Arm64HostBridgeInitialize (
  OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN  VOID                       *GuestRam,
  IN  UINT64                      GuestRamSize
  )
{
  UINTN  Index;

  if ((Context == NULL) || (GuestRam == NULL) || (GuestRamSize == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Context->GuestRam     = (UINT8 *)GuestRam;
  Context->GuestRamSize = GuestRamSize;
  for (Index = 0; Index < ARM64_HOST_BRIDGE_MAX_SERVICES; ++Index) {
    Context->Services[Index].Handler        = NULL;
    Context->Services[Index].HandlerContext = NULL;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64HostBridgeRegisterService (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT         *Context,
  IN     ARM64_HOST_BRIDGE_SERVICE         Service,
  IN     ARM64_HOST_BRIDGE_SERVICE_HANDLER Handler,
  IN     VOID                              *HandlerContext
  )
{
  UINTN  Index;

  if ((Context == NULL) || (Context->GuestRam == NULL) ||
      !InternalIsKnownService (Service) || (Handler == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Index = (UINTN)Service - 1;
  if (Context->Services[Index].Handler != NULL) {
    return EFI_ALREADY_STARTED;
  }

  Context->Services[Index].Handler        = Handler;
  Context->Services[Index].HandlerContext = HandlerContext;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64HostBridgeDispatch (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN     UINT64                     RequestOffset,
  IN     UINT64                     ResponseOffset
  )
{
  ARM64_HOST_BRIDGE_REQUEST_V1     Request;
  ARM64_HOST_BRIDGE_RESPONSE_V1    Response;
  ARM64_HOST_BRIDGE_SERVICE_ENTRY  *Service;
  UINT64                           BufferOffset;
  UINT32                           Transferred;
  UINT32                           ResultCode;
  UINT32                           ServiceMask;
  UINTN                            Index;
  EFI_STATUS                       Status;
  VOID                             *Buffer;

  if ((Context == NULL) || (Context->GuestRam == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = Arm64HostBridgeValidateGuestSpan (
             Context->GuestRamSize,
             ResponseOffset,
             sizeof (Response)
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Response = (ARM64_HOST_BRIDGE_RESPONSE_V1){ 0 };
  Response.Signature  = ARM64_HOST_BRIDGE_SIGNATURE;
  Response.Version    = ARM64_HOST_BRIDGE_VERSION;
  Response.HeaderSize = sizeof (Response);

  Status = Arm64HostBridgeValidateGuestSpan (
             Context->GuestRamSize,
             RequestOffset,
             sizeof (Request)
             );
  if (EFI_ERROR (Status) ||
      InternalSpansOverlap (RequestOffset, sizeof (Request), ResponseOffset, sizeof (Response))) {
    Response.Status = EFI_BAD_BUFFER_SIZE;
    InternalCopyBytes (
      Context->GuestRam + ResponseOffset,
      &Response,
      sizeof (Response)
      );
    return Response.Status;
  }

  InternalCopyBytes (&Request, Context->GuestRam + RequestOffset, sizeof (Request));
  Response.RequestId = Request.RequestId;
  Status = Arm64HostBridgeValidateRequest (
             &Request,
             sizeof (Request),
             Context->GuestRamSize,
             &BufferOffset
             );
  if (EFI_ERROR (Status) ||
      ((Request.BufferLength != 0) &&
       (InternalSpansOverlap (BufferOffset, Request.BufferLength, RequestOffset, sizeof (Request)) ||
        InternalSpansOverlap (BufferOffset, Request.BufferLength, ResponseOffset, sizeof (Response))))) {
    Response.Status = EFI_ERROR (Status) ? Status : EFI_INVALID_PARAMETER;
    InternalCopyBytes (
      Context->GuestRam + ResponseOffset,
      &Response,
      sizeof (Response)
      );
    return Response.Status;
  }

  if (Request.Operation == Arm64HostBridgeOperationDiscover) {
    ServiceMask = 0;
    if (Request.Service == 0) {
      for (Index = 0; Index < ARM64_HOST_BRIDGE_MAX_SERVICES; ++Index) {
        if (Context->Services[Index].Handler != NULL) {
          ServiceMask |= (UINT32)BIT0 << Index;
        }
      }

      Response.ResultCode = ServiceMask;
    } else {
      Service = &Context->Services[Request.Service - 1];
      Response.ResultCode = (Service->Handler != NULL) ? 1 : 0;
    }

    Response.Status = EFI_SUCCESS;
  } else {
    Service = &Context->Services[Request.Service - 1];
    if (Service->Handler == NULL) {
      Response.Status = EFI_NOT_FOUND;
    } else {
      Buffer      = (Request.BufferLength == 0) ? NULL : Context->GuestRam + BufferOffset;
      Transferred = 0;
      ResultCode  = 0;
      Status      = Service->Handler (
                      Service->HandlerContext,
                      Request.Operation,
                      Request.RequestCode,
                      Request.BufferAccess,
                      Buffer,
                      Request.BufferLength,
                      &Transferred,
                      &ResultCode
                      );
      if (Transferred > Request.BufferLength) {
        Status      = EFI_BAD_BUFFER_SIZE;
        Transferred = 0;
      }

      Response.Status       = Status;
      Response.ResultCode   = ResultCode;
      Response.BufferLength = Transferred;
    }
  }

  InternalCopyBytes (
    Context->GuestRam + ResponseOffset,
    &Response,
    sizeof (Response)
    );
  return Response.Status;
}

EFI_STATUS
EFIAPI
Arm64HostBridgeHandleHvc (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN     UINT16                     Immediate,
  IN OUT UINT64                     *X0RequestOffsetAndStatus,
  IN     UINT64                     X1ResponseOffset
  )
{
  EFI_STATUS  Status;

  if ((Context == NULL) || (X0RequestOffsetAndStatus == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (Immediate != ARM64_HOST_BRIDGE_HVC_IMMEDIATE) {
    return EFI_UNSUPPORTED;
  }

  Status                    = Arm64HostBridgeDispatch (
                                Context,
                                *X0RequestOffsetAndStatus,
                                X1ResponseOffset
                                );
  *X0RequestOffsetAndStatus = (UINT64)Status;
  return Status;
}

EFI_STATUS
EFIAPI
Arm64HostBridgeHandleException (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN     UINT64                     EsrEl2,
  IN OUT UINT64                     *X0RequestOffsetAndStatus,
  IN     UINT64                     X1ResponseOffset
  )
{
  UINT16  Immediate;
  UINT64  ExceptionClass;

  ExceptionClass = (EsrEl2 >> ARM64_HOST_BRIDGE_ESR_EC_SHIFT) & ARM64_HOST_BRIDGE_ESR_EC_MASK;
  if (ExceptionClass != ARM64_HOST_BRIDGE_ESR_EC_HVC64) {
    return EFI_UNSUPPORTED;
  }

  Immediate = (UINT16)(EsrEl2 & ARM64_HOST_BRIDGE_ESR_ISS_MASK);
  return Arm64HostBridgeHandleHvc (
           Context,
           Immediate,
           X0RequestOffsetAndStatus,
           X1ResponseOffset
           );
}
