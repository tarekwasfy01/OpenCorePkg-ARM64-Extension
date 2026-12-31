/* EFI application entry and service dispatch for the ARM64 TCG runtime.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Arm64EfiRunner.h"
#include "Arm64PeImage.h"
#include "../Efi/BootServices.h"
#include "../Efi/Bytes.h"

EFI_STATUS
EFIAPI
OcArm64RunEfi (IN CONST OC_ARM64_EFI_RUN *Request, OUT UINT64 *GuestStatus)
{
  OcPeImage Image;
  OcEfiConsole Console;
  OcEfiMemory Memory;
  OcEfiBoot Boot;
  ARM64_TCG_RUNTIME *Runtime = NULL;
  ARM64_TCG_CPU_STATE Cpu;
  ARM64_TCG_EXIT Exit;
  OcEl1State El1;
  EFI_STATUS Status;
  UINT64 Base, ImageBase, Arena, End, Return;
  UINT32 Steps = 0, OptionsSize = 0;
  UINT8 *Ram;

  if (!Request || !GuestStatus || !Request->Image || !Request->InstructionLimit)
    return EFI_INVALID_PARAMETER;
  *GuestStatus = OC_EFI_UNSUPPORTED;
  Status = Arm64TcgValidateConfig (&Request->Memory);
  if (EFI_ERROR (Status)) return Status;
  if (OcPeInspect (Request->Image, Request->ImageSize, &Image) != OcPeSuccess)
    return EFI_LOAD_ERROR;
  Base = Request->Memory.GuestRamBase;
  if (Request->Memory.GuestRamSize < 0x30000ULL + Image.image_size ||
      Base > MAX_UINT64 - Request->Memory.GuestRamSize)
    return EFI_BAD_BUFFER_SIZE;
  End = Base + Request->Memory.GuestRamSize;
  ImageBase = Base + 0x10000;
  Arena = (ImageBase + Image.image_size + EFI_PAGE_MASK) & ~(UINT64)EFI_PAGE_MASK;
  Return = End - 0x10000;
  if (Arena >= Return || Return - Arena < EFI_PAGE_SIZE) return EFI_BAD_BUFFER_SIZE;
  Ram = Request->Memory.GuestRam;
  if (OcPeLoad (Request->Image, Request->ImageSize, Ram + 0x10000,
                Image.image_size, ImageBase, &Image) != OcPeSuccess)
    return EFI_LOAD_ERROR;
  if (!OcEfiConsoleInitAt (&Console, Ram, Request->Memory.GuestRamSize, Base,
                           Base+0x100, Base+0x200, Base+0x300) ||
      !OcEfiMemoryInit (&Memory, Arena, (Return-Arena)/EFI_PAGE_SIZE) ||
      !OcEfiBootInit (&Boot, &Console, &Memory, Base+0x400, Base+0x800, Base+0x1000))
    return EFI_INVALID_PARAMETER;
  if (Request->Arguments && *Request->Arguments) {
    UINT8 *Options = OcEfiGuestSpan (&Console, Base+0x2000, 8194);
    if (!Options) return EFI_BAD_BUFFER_SIZE;
    UINTN Length = 0;
    while (Request->Arguments[Length]) {
      if (Length >= 4096 || (UINT8)Request->Arguments[Length] > 127) return EFI_INVALID_PARAMETER;
      EfiPut (Options + Length*2, (UINT8)Request->Arguments[Length], 2);
      ++Length;
    }
    EfiPut (Options + Length*2, 0, 2);
    OptionsSize = (UINT32)(Length*2 + 2);
  }
  if (!OcEfiBootLoadedImage (&Boot, Base+0x1100, ImageBase, Image.image_size,
                            OptionsSize ? Base+0x2000 : 0, OptionsSize))
    return EFI_INVALID_PARAMETER;
  /* A return address outside the loaded image lets us detect EFI entry return. */
  Cpu = (ARM64_TCG_CPU_STATE){0};
  El1 = (OcEl1State){0};
  Cpu.Pc = ImageBase + Image.entry_rva;
  Cpu.Sp = End & ~15ULL;
  Cpu.X[0] = Base+0x1000;
  Cpu.X[1] = Console.system_table;
  Cpu.X[30] = Return;
  Cpu.Pstate = 0x3c5;
  Status = Arm64TcgRuntimeCreate (&Request->Memory, &Runtime);
  if (EFI_ERROR (Status)) return Status;
  Status = Arm64TcgRuntimeSetEl1 (Runtime, &El1);
  if (EFI_ERROR (Status)) goto Finish;
  while (Steps < Request->InstructionLimit) {
    if (Cpu.Pc == Return) {
      *GuestStatus = Cpu.X[0];
      Status = EFI_SUCCESS;
      goto Finish;
    }
    UINT32 Limit = Request->InstructionLimit - Steps;
    if (Limit > 64) Limit = 64;
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, Limit, &Exit);
    if (EFI_ERROR (Status) || Exit.InstructionCount > Limit) {
      Status = EFI_DEVICE_ERROR;
      goto Finish;
    }
    Steps += Exit.InstructionCount;
    if (Exit.Reason == Arm64TcgExitHvc) {
      if (OcEfiConsoleDispatch (&Console, Cpu.Pc, Exit.Esr, &Cpu.X[0], Cpu.X[1],
                                Request->ConsoleSink, Request->ConsoleContext) ||
          OcEfiBootDispatch (&Boot, Cpu.Pc, Exit.Esr, Cpu.X))
        continue;
      Status = EFI_UNSUPPORTED;
      goto Finish;
    }
    if (!Exit.InstructionCount ||
        (Exit.Reason != Arm64TcgExitBlockComplete && Exit.Reason != Arm64TcgExitInstructionLimit)) {
      Status = EFI_UNSUPPORTED;
      goto Finish;
    }
  }
  Status = EFI_TIMEOUT;
Finish:
  Arm64TcgRuntimeDestroy (&Runtime);
  return Status;
}
