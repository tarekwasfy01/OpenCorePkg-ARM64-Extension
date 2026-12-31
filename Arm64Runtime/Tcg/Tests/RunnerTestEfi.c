/* Exercise the ARM64 EFI runner with a synthetic PE application.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <Uefi.h>
#include "../../Loader/Arm64EfiRunner.h"
#ifdef OC_EFI_RUNNER_TEST
#include "RunnerFixture.h"

EFI_STATUS
EFIAPI
Arm64TestEfiRunner (EFI_BOOT_SERVICES *Bs)
{
  EFI_PHYSICAL_ADDRESS Ram = 0;
  OC_ARM64_EFI_RUN Request;
  UINT64 GuestStatus;
  EFI_STATUS Status = Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, 256, &Ram);
  if (EFI_ERROR (Status)) return Status;
  Bs->SetMem (&Request, sizeof (Request), 0);
  Bs->SetMem ((VOID *)(UINTN)Ram, 256 * EFI_PAGE_SIZE, 0);
  Request.Memory.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  Request.Memory.StructureSize = sizeof (Request.Memory);
  Request.Memory.GuestRam = (VOID *)(UINTN)Ram;
  Request.Memory.GuestRamBase = 0x100000;
  Request.Memory.GuestRamSize = 256 * EFI_PAGE_SIZE;
  Request.Memory.CodeCachePageCount = 16;
  Request.Image = mRunnerFixture;
  Request.ImageSize = sizeof (mRunnerFixture);
  Request.InstructionLimit = 100;
  Status = OcArm64RunEfi (&Request, &GuestStatus);
  if (!EFI_ERROR (Status) && GuestStatus != 42) Status = EFI_DEVICE_ERROR;
  Bs->FreePages (Ram, 256);
  return Status;
}
#endif
