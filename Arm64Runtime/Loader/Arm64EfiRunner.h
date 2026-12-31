/* Run an authorized ARM64 EFI application in the TCG runtime.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_ARM64_EFI_RUNNER_H
#define OC_ARM64_EFI_RUNNER_H
#include "../Tcg/Arm64TcgRuntime.h"
#include "../Efi/Console.h"

typedef struct {
  ARM64_TCG_RUNTIME_CONFIG Memory;
  const VOID *Image;
  UINTN ImageSize;
  UINT32 InstructionLimit;
  const CHAR8 *Arguments; ///< Optional ASCII EFI load options.
  OcEfiConsoleSink ConsoleSink;
  VOID *ConsoleContext;
} OC_ARM64_EFI_RUN;

/* Image must already have been authorized by the caller's boot policy.
   GuestRam is caller-owned writable storage. This bounded runner provides
   only the EFI services implemented by Efi/ and does not boot a kernel. */
EFI_STATUS
EFIAPI
OcArm64RunEfi (IN CONST OC_ARM64_EFI_RUN *Request, OUT UINT64 *GuestStatus);
#endif
