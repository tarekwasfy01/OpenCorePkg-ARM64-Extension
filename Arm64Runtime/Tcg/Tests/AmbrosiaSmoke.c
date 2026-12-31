/** @file
  Execute the public Ambrosia firmware prefix in the EFI runtime.
  This diagnostic stops at the first unsupported instruction or its step limit.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include <Uefi.h>
#include "../Arm64TcgRuntime.h"
#include "../GuestMemory.h"

#ifdef OC_AMBROSIA_SMOKE
#include "AmbrosiaFixture.h"
#include "../../Platform/Mmio/Pl011.h"
#include "../../Platform/Mmio/AvpRtc.h"
#include "../../Platform/Mmio/Bdif.h"

STATIC VOID
PrintHex (CHAR16 *Out, UINT64 Value, UINTN Digits)
{
  CONST CHAR16 Hex[] = L"0123456789ABCDEF";
  for (UINTN I = 0; I < Digits; ++I) {
    Out[Digits - I - 1] = Hex[Value & 15];
    Value >>= 4;
  }
}

STATIC UINT64
ReadTsc (VOID)
{
  UINT32 Low, High;
  __asm__ volatile ("lfence; rdtsc" : "=a" (Low), "=d" (High) :: "memory");
  return ((UINT64)High << 32) | Low;
}

/* Deterministic clock for the smoke harness, in microseconds. */
STATIC UINT64
SmokeClock (VOID *Context)
{
  return *(UINT64 *)Context;
}

STATIC VOID *
ResolveDma (VOID *Context, UINT64 Address, size_t Length)
{
  VOID *Span = NULL;
  if (EFI_ERROR (Arm64TcgResolveSpan (Context, Address, Length, &Span))) return NULL;
  return Span;
}

EFI_STATUS
EFIAPI
Arm64TcgAmbrosiaSmoke (EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_BOOT_SERVICES *Bs = SystemTable->BootServices;
  EFI_PHYSICAL_ADDRESS Ram = 0, Firmware = 0, ConfigPage = 0;
  ARM64_TCG_RUNTIME_CONFIG Config;
  ARM64_TCG_RUNTIME *Runtime = NULL;
  ARM64_TCG_CPU_STATE Cpu;
  ARM64_TCG_EXIT Exit;
  OcEl1State El1;
  OcEl1Registers Regs;
  EFI_STATUS Status;
  UINTN Steps = 0;
  UINT64 Start, Elapsed, GuestMicros = 0;
  ARM64_TCG_STATS Stats;
  OcMmioBus Bus;
  OcPl011 Uart;
  OcAvpRtc Rtc = { SmokeClock, &GuestMicros, 0, 0 };
  OcBdif Bdif = { ResolveDma, NULL, &Config };
  UINT32 Word = 0;
  VOID *Bytes;
  Status = Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, 1, &Ram);
  if (EFI_ERROR (Status)) return Status;
  Status = Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, 256, &Firmware);
  if (EFI_ERROR (Status)) goto Finish;
  Status = Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, 16, &ConfigPage);
  if (EFI_ERROR (Status)) goto Finish;
  Bs->SetMem ((VOID *)(UINTN)ConfigPage, 16 * EFI_PAGE_SIZE, 0);
  *(UINT32 *)((UINT8 *)(UINTN)ConfigPage + 4) = 1;
  *(UINT64 *)((UINT8 *)(UINTN)ConfigPage + 0x20) = EFI_PAGE_SIZE;
  Bs->SetMem ((VOID *)(UINTN)Firmware, 256 * EFI_PAGE_SIZE, 0);
  Bs->CopyMem ((VOID *)(UINTN)Firmware, (VOID *)mAmbrosia, sizeof (mAmbrosia));
  Bs->SetMem (&Config, sizeof (Config), 0);
  Bs->SetMem (&Cpu, sizeof (Cpu), 0);
  Bs->SetMem (&El1, sizeof (El1), 0);
  Bs->SetMem (&Regs, sizeof (Regs), 0);
  Config.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  Config.StructureSize = sizeof (Config);
  Config.GuestRam = (VOID *)(UINTN)Ram;
  Config.GuestRamBase = 0x100000000ULL;
  Config.GuestRamSize = EFI_PAGE_SIZE;
  Config.AuxRam = (VOID *)(UINTN)Firmware;
  Config.AuxRamBase = 0x100000;
  Config.AuxRamSize = 256 * EFI_PAGE_SIZE;
  Config.ConfigRam = (VOID *)(UINTN)ConfigPage;
  Config.ConfigRamBase = 0x400000;
  Config.ConfigRamSize = 16 * EFI_PAGE_SIZE;
#ifdef OC_ARM64_QEMU_TCG
  Config.CodeCachePageCount = 16;
#else
  Config.CodeCachePageCount = 1;
#endif
  Status = Arm64TcgRuntimeCreate (&Config, &Runtime);
  if (EFI_ERROR (Status)) goto Finish;
  Status = Arm64TcgRuntimeSetEl1 (Runtime, &El1);
  if (EFI_ERROR (Status)) goto Finish;
  Status = Arm64TcgRuntimeSetSystem (Runtime, &Regs);
  if (EFI_ERROR (Status)) goto Finish;
  OcMmioInit (&Bus);
  OcPl011Init (&Uart);
  if (!OcMmioRegister (&Bus, 0x20010000, 0x10000, OcPl011Access, &Uart) ||
      !OcMmioRegister (&Bus, 0x30240000, 0x1000, OcAvpRtcAccess, &Rtc) ||
      !OcMmioRegister (&Bus, 0x30000000, 0x200000, OcBdifAccess, &Bdif)) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }
  Status = Arm64TcgRuntimeSetMmio (Runtime, &Bus);
  if (EFI_ERROR (Status)) goto Finish;
  Status = Arm64TcgRuntimeSetTimer (Runtime, 1000000);
  if (EFI_ERROR (Status)) goto Finish;
  Cpu.Pc = Config.AuxRamBase;
  Cpu.Pstate = 0x3c5;
  Bs->SetMem (&Exit, sizeof (Exit), 0);
  Start = ReadTsc ();
  for (; Steps < 65536; ++Steps) {
    GuestMicros++;
    Arm64TcgRuntimeAdvanceTimer (Runtime, 1);
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (Status) || Exit.InstructionCount != 1 ||
        Exit.Reason == Arm64TcgExitHalted) break;
  }
  Elapsed = ReadTsc () - Start;
  Bs->SetMem (&Stats, sizeof (Stats), 0);
  Arm64TcgRuntimeGetStats (Runtime, &Stats);
  if (!EFI_ERROR (Arm64TcgResolveSpan (&Config, Cpu.Pc, 4, &Bytes)))
    Word = *(UINT32 *)Bytes;
  CHAR16 Message[] = L"Ambrosia probe steps=00000000 pc=0000000000000000 opcode=00000000 exit=00\r\n";
  PrintHex (Message + 21, Steps, 8);
  PrintHex (Message + 33, Cpu.Pc, 16);
  PrintHex (Message + 57, Word, 8);
  PrintHex (Message + 71, Exit.Reason, 2);
  SystemTable->ConOut->OutputString (SystemTable->ConOut, Message);
  CHAR16 Metrics[] = L"Ambrosia metrics tsc=0000000000000000 translations=0000000000000000 hits=0000000000000000\r\n";
  PrintHex (Metrics + 21, Elapsed, 16);
  PrintHex (Metrics + 51, Stats.Translations, 16);
  PrintHex (Metrics + 73, Stats.CacheHits, 16);
  SystemTable->ConOut->OutputString (SystemTable->ConOut, Metrics);
  if (Exit.Reason == Arm64TcgExitMemoryFault) {
    CHAR16 Fault[] = L"Ambrosia memory fault=0000000000000000 x9=0000000000000000\r\n";
    PrintHex (Fault + 22, Exit.Far, 16);
    PrintHex (Fault + 42, Cpu.X[9], 16);
    SystemTable->ConOut->OutputString (SystemTable->ConOut, Fault);
  }
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS Ambrosia probe complete\r\n");
  // A diagnostic stop is expected while the instruction set remains partial.
Finish:
  if (Runtime != NULL) Arm64TcgRuntimeDestroy (&Runtime);
  if (ConfigPage) Bs->FreePages (ConfigPage, 16);
  if (Firmware) Bs->FreePages (Firmware, 256);
  if (Ram) Bs->FreePages (Ram, 1);
  return Status;
}
#endif
