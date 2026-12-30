/** @file
  Runtime entry points until the TCG backend is linked.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "Arm64TcgRuntime.h"

EFI_STATUS
EFIAPI
Arm64TcgRuntimeCreate (
  IN CONST ARM64_TCG_RUNTIME_CONFIG  *Config,
  OUT ARM64_TCG_RUNTIME               **Runtime
  )
{
  EFI_STATUS Status;

  if (Runtime == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *Runtime = NULL;
  Status = Arm64TcgValidateConfig (Config);
  return EFI_ERROR (Status) ? Status : EFI_UNSUPPORTED;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeRunBlock (
  IN OUT ARM64_TCG_RUNTIME    *Runtime,
  IN OUT ARM64_TCG_CPU_STATE  *Cpu,
  IN UINT32                   MaxInstructions,
  OUT ARM64_TCG_EXIT          *Exit
  )
{
  if ((Runtime == NULL) || (Cpu == NULL) || (Exit == NULL) || (MaxInstructions == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  return EFI_UNSUPPORTED;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeDestroy (
  IN OUT ARM64_TCG_RUNTIME  **Runtime
  )
{
  if (Runtime == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  return (*Runtime == NULL) ? EFI_SUCCESS : EFI_UNSUPPORTED;
}
