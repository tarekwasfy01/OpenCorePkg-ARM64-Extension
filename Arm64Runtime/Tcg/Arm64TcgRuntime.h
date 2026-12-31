/** @file
  Narrow host/guest ABI for the first in-process ARM64 TCG prototype.

  The ABI intentionally starts with one CPU and bounded flat guest RAM. It
  does not expose a QEMU CPUState layout or host pointers to guest code.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#ifndef ARM64_TCG_RUNTIME_H
#define ARM64_TCG_RUNTIME_H

#include <Uefi.h>
#include "Mmu/Stage1.h"
#include "Exceptions/El1.h"
#include "System/Registers.h"
#include "../Platform/Timer/GenericTimer.h"
#include "../Platform/Mmio/Bus.h"
#include "../Platform/Gic/GicV3.h"

#define ARM64_TCG_RUNTIME_ABI_VERSION  4U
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
  UINT64  GuestRamBase;  ///< Guest physical address of the first RAM byte.
  VOID    *AuxRam;       ///< Optional second writable RAM window, e.g. firmware.
  UINT64  AuxRamBase;
  UINT64  AuxRamSize;
  VOID    *ConfigRam;     ///< Optional VMApple configuration window.
  UINT64  ConfigRamBase;
  UINT64  ConfigRamSize;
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
  GuestRamBase is the physical guest address of the window, not a host pointer.
  The optional auxiliary window has the same lifetime and alignment rules.
  Guest and host ranges must not overlap between windows.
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
  Enable bounded EL1 stage-1 translation for subsequent block fetches and
  loads/stores. Pass NULL for an unavailable region. Passing both NULL
  restores flat addressing. Configurations are copied into the runtime.

  The caller must reject unsupported architectural features before calling.
**/
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetTranslation (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN CONST OcS1Config     *Lower OPTIONAL,
  IN CONST OcS1Config     *Upper OPTIONAL
  );

/** Enable or disable the restricted EL1 synchronous exception model.
  State is copied; pass NULL to disable it. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetEl1 (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN CONST OcEl1State     *State OPTIONAL
  );

/** Read the current EL1 exception registers after guest execution. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeGetEl1 (
  IN CONST ARM64_TCG_RUNTIME *Runtime,
  OUT OcEl1State             *State
  );

/** Enable EL1 system registers and derive the active stage-1 mappings.
  The supplied register state is copied. Passing NULL disables the model. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetSystem (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN CONST OcEl1Registers *Registers OPTIONAL
  );

/** Read the current EL1 system registers. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeGetSystem (
  IN CONST ARM64_TCG_RUNTIME *Runtime,
  OUT OcEl1Registers        *Registers
  );

/** Attach a single-CPU interrupt controller. Its MMIO regions must be
  registered on the machine bus separately. The caller retains ownership. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetGic (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN OUT OcGicV3           *Gic OPTIONAL
  );

/** Attach a physical MMIO bus. The caller retains ownership until detached.
  Device regions take precedence over RAM for data accesses only. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetMmio (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN CONST OcMmioBus       *Bus OPTIONAL
  );

/** Enable VMApple firmware-call handling. Other HVC calls still exit to the
  caller. This does not enable any other VMApple device. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetVmappleCalls (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN BOOLEAN               Enabled
  );

/** Configure the virtual generic timer. Zero frequency disables it. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetTimer (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN UINT32                 Frequency
  );

/** Advance the virtual counter by machine-supplied ticks. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeAdvanceTimer (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN UINT64                 Ticks
  );

/** Set the external IRQ line. A pending level is sampled at block entry.
  The device must deassert the line after its interrupt is acknowledged. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetIrq (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN BOOLEAN               Asserted
  );

typedef struct {
  UINT64 Translations;
  UINT64 CacheHits;
  UINT64 CacheMisses;
} ARM64_TCG_STATS;

/** Read runtime counters. Only translated blocks contribute to these counts. */
EFI_STATUS
EFIAPI
Arm64TcgRuntimeGetStats (
  IN CONST ARM64_TCG_RUNTIME *Runtime,
  OUT ARM64_TCG_STATS        *Stats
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
