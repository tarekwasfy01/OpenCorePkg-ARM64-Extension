/** @file
  Narrow host/guest ABI for the first in-process ARM64 TCG prototype.

  The ABI intentionally starts with one CPU and bounded flat guest RAM. It
  does not expose a QEMU CPUState layout or host pointers to guest code.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#ifndef ARM64_TCG_RUNTIME_H
#define ARM64_TCG_RUNTIME_H

#include <Uefi.h>

#define ARM64_TCG_RUNTIME_ABI_VERSION  1U
#define ARM64_TCG_DEFAULT_BLOCK_LIMIT  256U

typedef struct ARM64_TCG_RUNTIME ARM64_TCG_RUNTIME;

typedef enum {
  Arm64TcgExitBlockComplete = 0,
  Arm64TcgExitInstructionLimit,
  Arm64TcgExitGuestException,
  Arm64TcgExitHvc,
  Arm64TcgExitMemoryFault,
  Arm64TcgExitUnsupportedInstruction,
  Arm64TcgExitHalted,
  Arm64TcgExitInternalError
} ARM64_TCG_EXIT_REASON;

typedef struct {
  UINT64  X[31];
  UINT64  Sp;
  UINT64  Pc;
  UINT64  Pstate;
} ARM64_TCG_CPU_STATE;

typedef struct {
  UINT32  AbiVersion;
  UINT32  StructureSize;
  VOID    *GuestRam;
  UINT64  GuestRamSize;
  UINT32  CodeCachePageCount;
  UINT32  Reserved;
} ARM64_TCG_RUNTIME_CONFIG;

typedef struct {
  ARM64_TCG_EXIT_REASON  Reason;
  UINT32                 InstructionCount;
  UINT64                 Pc;
  UINT64                 Esr;
  UINT64                 Far;
} ARM64_TCG_EXIT;

/** Validate the configuration without allocating runtime resources. **/
EFI_STATUS
EFIAPI
Arm64TcgValidateConfig (
  IN CONST ARM64_TCG_RUNTIME_CONFIG  *Config
  );

/**
  Create the limited boot-services translation prototype over flat guest RAM.

  GuestRam must remain allocated and at the same host address until Destroy.
  Its size must be page-aligned. Guest PCs and addresses are offsets into it.
  This ABI does not transfer RAM ownership. The prototype requires active EFI
  boot services and does not provide a complete AArch64 system emulator.

  @param[in]  Config   Versioned runtime configuration.
  @param[out] Runtime  Receives the new opaque runtime on success.

  @retval EFI_SUCCESS           Runtime created.
  @retval EFI_INVALID_PARAMETER Invalid version, size, or memory range.
  @retval EFI_UNSUPPORTED       Required TCG backend is unavailable.
**/
EFI_STATUS
EFIAPI
Arm64TcgRuntimeCreate (
  IN  CONST ARM64_TCG_RUNTIME_CONFIG  *Config,
  OUT ARM64_TCG_RUNTIME               **Runtime
  );

/**
  Translate and execute one bounded, supported A64 block in the EFI process.

  CPU state and guest RAM are updated in place. Unsupported instructions and
  invalid flat RAM spans are reported in Exit. The supported instruction set
  is documented in Qemu/Emitter/README.md.

  @param[in,out] Runtime            Initialized runtime context.
  @param[in,out] Cpu                ARM64 architectural state.
  @param[in]     MaxInstructions    Non-zero instruction limit for this call.
  @param[out]    Exit               Guest exit details.

  @retval EFI_SUCCESS           A guest exit was recorded.
  @retval EFI_INVALID_PARAMETER Invalid argument or instruction limit.
  @retval EFI_DEVICE_ERROR      TCG/runtime failure.
**/
EFI_STATUS
EFIAPI
Arm64TcgRuntimeRunBlock (
  IN OUT ARM64_TCG_RUNTIME       *Runtime,
  IN OUT ARM64_TCG_CPU_STATE     *Cpu,
  IN     UINT32                   MaxInstructions,
  OUT    ARM64_TCG_EXIT          *Exit
  );

/**
  Destroy a runtime and release its JIT pages.

  @param[in,out] Runtime  Runtime handle; set to NULL after successful destroy.

  @retval EFI_SUCCESS      Runtime destroyed.
  @retval EFI_DEVICE_ERROR Code pages could not be released.
**/
EFI_STATUS
EFIAPI
Arm64TcgRuntimeDestroy (
  IN OUT ARM64_TCG_RUNTIME  **Runtime
  );

#endif
