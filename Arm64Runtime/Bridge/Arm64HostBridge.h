/** @file
  Versioned guest-to-host ABI for per-device host services.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#ifndef ARM64_HOST_BRIDGE_H
#define ARM64_HOST_BRIDGE_H

#include <Uefi.h>

#define ARM64_HOST_BRIDGE_SIGNATURE       SIGNATURE_32 ('A', 'H', 'B', '1')
#define ARM64_HOST_BRIDGE_VERSION         1U
#define ARM64_HOST_BRIDGE_HVC_IMMEDIATE   0x4F43U
#define ARM64_HOST_BRIDGE_MAX_BUFFER      (1024U * 1024U)
#define ARM64_HOST_BRIDGE_ESR_EC_SHIFT    26U
#define ARM64_HOST_BRIDGE_ESR_EC_MASK     0x3FU
#define ARM64_HOST_BRIDGE_ESR_EC_HVC64    0x16U
#define ARM64_HOST_BRIDGE_ESR_ISS_MASK    0xFFFFU

// HVC #0x4F43 ABI: X0=request guest-RAM offset, X1=response guest-RAM offset.
// On return, X0 contains EFI_STATUS. The host writes the response structure
// only after validating both guest spans. No other guest register is an input.

/** Host services exposed by a guest-visible device adapter. */
typedef enum ARM64_HOST_BRIDGE_SERVICE_ {
  Arm64HostBridgeServiceBlock      = 1,
  Arm64HostBridgeServiceNetwork    = 2,
  Arm64HostBridgeServiceUsb        = 3,
  Arm64HostBridgeServiceAudio      = 4,
  Arm64HostBridgeServiceInput      = 5,
  Arm64HostBridgeServiceEntropy    = 6,
  Arm64HostBridgeServiceDisplay    = 7,
} ARM64_HOST_BRIDGE_SERVICE;

/** Fixed-width operations supported by the bridge dispatcher. */
typedef enum ARM64_HOST_BRIDGE_OPERATION_ {
  Arm64HostBridgeOperationDiscover = 1,
  Arm64HostBridgeOperationOpen     = 2,
  Arm64HostBridgeOperationClose    = 3,
  Arm64HostBridgeOperationCall     = 4,
} ARM64_HOST_BRIDGE_OPERATION;

#define ARM64_HOST_BRIDGE_BUFFER_HOST_READ   BIT0
#define ARM64_HOST_BRIDGE_BUFFER_HOST_WRITE  BIT1
#define ARM64_HOST_BRIDGE_BUFFER_MASK        (ARM64_HOST_BRIDGE_BUFFER_HOST_READ | ARM64_HOST_BRIDGE_BUFFER_HOST_WRITE)

#define ARM64_HOST_BRIDGE_MAX_SERVICES       7U

/**
  Request copied from guest RAM before the host examines it.

  BufferOffset is an offset from the start of guest RAM, never a host pointer
  or a guest virtual address. RequestCode is interpreted only by the selected
  service adapter. The structure is fixed-size for version 1.
**/
typedef struct {
  UINT32    Signature;
  UINT16    Version;
  UINT16    HeaderSize;
  UINT32    TotalSize;
  UINT16    Operation;
  UINT16    BufferAccess;
  UINT32    Service;
  UINT32    RequestCode;
  UINT64    RequestId;
  UINT64    BufferOffset;
  UINT32    BufferLength;
  UINT32    Reserved;
} ARM64_HOST_BRIDGE_REQUEST_V1;

/** Response written by the host after validating and dispatching a request. */
typedef struct {
  UINT32    Signature;
  UINT16    Version;
  UINT16    HeaderSize;
  UINT64    RequestId;
  UINT64    Status;       ///< EFI_STATUS value widened to keep the wire ABI fixed-width.
  UINT32    ResultCode;
  UINT32    BufferLength;
  UINT32    Reserved;
} ARM64_HOST_BRIDGE_RESPONSE_V1;

STATIC_ASSERT (sizeof (ARM64_HOST_BRIDGE_REQUEST_V1) == 48, "Bridge request ABI size changed");
STATIC_ASSERT (sizeof (ARM64_HOST_BRIDGE_RESPONSE_V1) == 40, "Bridge response ABI size changed");

/** Device-service callback invoked only after request and RAM checks pass. */
typedef EFI_STATUS (EFIAPI *ARM64_HOST_BRIDGE_SERVICE_HANDLER)(
  IN  VOID     *HandlerContext,
  IN  UINT16   Operation,
  IN  UINT32   RequestCode,
  IN  UINT16   BufferAccess,
  IN  VOID     *Buffer,
  IN  UINT32   BufferSize,
  OUT UINT32   *Transferred,
  OUT UINT32   *ResultCode
  );

typedef struct {
  ARM64_HOST_BRIDGE_SERVICE_HANDLER  Handler;
  VOID                               *HandlerContext;
} ARM64_HOST_BRIDGE_SERVICE_ENTRY;

/** State owned by one translated guest. Calls into this state must be serialized. */
typedef struct {
  UINT8                             *GuestRam;
  UINT64                             GuestRamSize;
  ARM64_HOST_BRIDGE_SERVICE_ENTRY    Services[ARM64_HOST_BRIDGE_MAX_SERVICES];
} ARM64_HOST_BRIDGE_CONTEXT;

/**
  Validate a copied request and its guest-RAM buffer span.

  @param[in]  Request             Host copy of the guest request.
  @param[in]  AvailableBytes      Bytes copied from guest RAM for the request.
  @param[in]  GuestRamSize        Total guest RAM size in bytes.
  @param[out] BufferOffset        Validated guest-RAM offset, if present.

  @retval EFI_SUCCESS             Request and buffer span are valid.
  @retval EFI_INVALID_PARAMETER   A pointer or fixed request field is invalid.
  @retval EFI_BAD_BUFFER_SIZE     The request or its buffer exceeds its bound.
**/
EFI_STATUS
EFIAPI
Arm64HostBridgeValidateRequest (
  IN  CONST ARM64_HOST_BRIDGE_REQUEST_V1  *Request,
  IN  UINTN                                AvailableBytes,
  IN  UINT64                               GuestRamSize,
  OUT UINT64                               *BufferOffset
  );

/**
  Validate a non-empty byte span within guest RAM.

  @param[in] GuestRamSize  Total guest RAM size in bytes.
  @param[in] Offset        Guest-RAM byte offset.
  @param[in] Length        Requested byte length.

  @retval EFI_SUCCESS       The complete span is within guest RAM.
  @retval EFI_BAD_BUFFER_SIZE  The span is empty, overflows, or exceeds guest RAM.
**/
EFI_STATUS
EFIAPI
Arm64HostBridgeValidateGuestSpan (
  IN UINT64  GuestRamSize,
  IN UINT64  Offset,
  IN UINT64  Length
  );

/** Initialize bridge state for one guest RAM allocation. */
EFI_STATUS
EFIAPI
Arm64HostBridgeInitialize (
  OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN  VOID                       *GuestRam,
  IN  UINT64                      GuestRamSize
  );

/** Register one service before guest execution begins. Duplicate registration is refused. */
EFI_STATUS
EFIAPI
Arm64HostBridgeRegisterService (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT        *Context,
  IN     ARM64_HOST_BRIDGE_SERVICE        Service,
  IN     ARM64_HOST_BRIDGE_SERVICE_HANDLER Handler,
  IN     VOID                             *HandlerContext
  );

/** Validate, dispatch and answer one HVC request for a serialized guest. */
EFI_STATUS
EFIAPI
Arm64HostBridgeDispatch (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN     UINT64                     RequestOffset,
  IN     UINT64                     ResponseOffset
  );

/** Handle the HVC immediate decoded by a future TCG exception hook. */
EFI_STATUS
EFIAPI
Arm64HostBridgeHandleHvc (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN     UINT16                     Immediate,
  IN OUT UINT64                     *X0RequestOffsetAndStatus,
  IN     UINT64                     X1ResponseOffset
  );

/** Decode an AArch64 HVC64 syndrome and route this bridge's call. */
EFI_STATUS
EFIAPI
Arm64HostBridgeHandleException (
  IN OUT ARM64_HOST_BRIDGE_CONTEXT  *Context,
  IN     UINT64                     EsrEl2,
  IN OUT UINT64                     *X0RequestOffsetAndStatus,
  IN     UINT64                     X1ResponseOffset
  );

#endif // ARM64_HOST_BRIDGE_H
