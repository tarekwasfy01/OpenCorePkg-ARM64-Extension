/** @file
  Execute the public Ambrosia firmware prefix in the EFI runtime.
  This diagnostic stops at the first unsupported instruction or its step limit.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include <Uefi.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>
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

typedef struct {
  CHAR16 Text[1024];
  UINTN Count;
} SmokeSerial;

STATIC VOID
SmokeSerialWrite (VOID *Context, UINT8 Byte)
{
  SmokeSerial *Serial = Context;
  if (Serial->Count + 1 < sizeof (Serial->Text) / sizeof (Serial->Text[0]))
    Serial->Text[Serial->Count++] = Byte < 128 ? Byte : '?';
}

/* Deterministic clock for the smoke harness, in microseconds. */
STATIC UINT64
SmokeClock (VOID *Context)
{
  return *(UINT64 *)Context;
}

/* Optional raw disk on the EFI test volume. The file stays open during the probe. */
#ifndef OC_AMBROSIA_BLOCK
STATIC EFI_FILE_PROTOCOL *
OpenSmokeDisk (EFI_BOOT_SERVICES *Bs)
{
  EFI_GUID Guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
  EFI_HANDLE *Handles = NULL;
  UINTN Count = 0;
  EFI_FILE_PROTOCOL *File = NULL;
  if (EFI_ERROR (Bs->LocateHandleBuffer (ByProtocol, &Guid, NULL, &Count, &Handles))) return NULL;
  for (UINTN I = 0; I < Count && File == NULL; ++I) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
    EFI_FILE_PROTOCOL *Root;
    if (EFI_ERROR (Bs->HandleProtocol (Handles[I], &Guid, (VOID **)&Fs))) continue;
    if (EFI_ERROR (Fs->OpenVolume (Fs, &Root))) continue;
    if (EFI_ERROR (Root->Open (Root, &File, L"\\root.img", EFI_FILE_MODE_READ, 0))) File = NULL;
    Root->Close (Root);
  }
  Bs->FreePool (Handles);
  return File;
}
#endif

typedef struct {
  ARM64_TCG_RUNTIME_CONFIG *Config;
  EFI_FILE_PROTOCOL *Disk;
  EFI_BLOCK_IO_PROTOCOL *Block;
  EFI_BOOT_SERVICES *Bs;
  VOID *Bounce;
  UINTN BouncePages;
} SmokeDiskContext;

#ifdef OC_AMBROSIA_BLOCK
/* Select the largest whole disk in the isolated QEMU test machine.
   The raw test image is attached read only by run-efi.sh. */
STATIC VOID
OpenSmokeBlock (SmokeDiskContext *State)
{
  EFI_GUID Guid = EFI_BLOCK_IO_PROTOCOL_GUID;
  EFI_GUID PathGuid = EFI_DEVICE_PATH_PROTOCOL_GUID;
  EFI_HANDLE *Handles = NULL;
  UINTN Count = 0;
  UINT64 Best = 0;
  EFI_BOOT_SERVICES *Bs = State->Bs;
  if (EFI_ERROR (Bs->LocateHandleBuffer (ByProtocol, &Guid, NULL, &Count, &Handles))) return;
  for (UINTN I = 0; I < Count; ++I) {
    EFI_BLOCK_IO_PROTOCOL *Block;
    if (EFI_ERROR (Bs->HandleProtocol (Handles[I], &Guid, (VOID **)&Block))) continue;
    EFI_DEVICE_PATH_PROTOCOL *Path;
    BOOLEAN Scsi = FALSE;
    if (EFI_ERROR (Bs->HandleProtocol (Handles[I], &PathGuid, (VOID **)&Path))) continue;
    UINT8 *Node = (UINT8 *)Path;
    for (UINTN Bytes = 0; Bytes < 4096;) {
      UINTN Len = Node[2] | ((UINTN)Node[3] << 8);
      if (Len < 4 || Len > 4096 - Bytes || Node[0] == 0x7f) break;
      if (Node[0] == 3 && Node[1] == 2) Scsi = TRUE;
      Node += Len; Bytes += Len;
    }
    if (!Scsi) continue;
    EFI_BLOCK_IO_MEDIA *Media = Block->Media;
    if (!Media->MediaPresent || Media->LogicalPartition || !Media->BlockSize ||
        Media->BlockSize > 65536 || Media->IoAlign > EFI_PAGE_SIZE) continue;
    UINT64 Size = (Media->LastBlock + 1) * (UINT64)Media->BlockSize;
    if (Size > Best) { Best = Size; State->Block = Block; }
  }
  Bs->FreePool (Handles);
  if (State->Block) {
    State->BouncePages = (State->Block->Media->BlockSize + EFI_PAGE_SIZE - 1) / EFI_PAGE_SIZE;
    EFI_PHYSICAL_ADDRESS Address = 0;
    if (EFI_ERROR (Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, State->BouncePages, &Address)))
      State->Block = NULL;
    else State->Bounce = (VOID *)(UINTN)Address;
  }
}

#endif

STATIC int
ReadSmokeDisk (VOID *Context, unsigned Disk, UINT64 Offset, VOID *Buffer, size_t Length)
{
  SmokeDiskContext *State = Context;
  UINTN Size = Length;
  if (Disk != 0) return 0;
  if (State->Block) {
    EFI_BLOCK_IO_MEDIA *Media = State->Block->Media;
    UINTN BlockSize = Media->BlockSize;
    UINT8 *Out = Buffer;
    while (Length) {
      UINT64 Lba = Offset / BlockSize;
      UINTN Start = (UINTN)(Offset % BlockSize);
      UINTN Part = BlockSize - Start;
      if (Part > Length) Part = Length;
      if (Lba > Media->LastBlock ||
          EFI_ERROR (State->Block->ReadBlocks (State->Block, Media->MediaId, Lba, BlockSize, State->Bounce))) return 0;
      State->Bs->CopyMem (Out, (UINT8 *)State->Bounce + Start, Part);
      Out += Part; Offset += Part; Length -= Part;
    }
    return 1;
  }
  if (!State->Disk) return 0;
  if (EFI_ERROR (State->Disk->SetPosition (State->Disk, Offset))) return 0;
  if (EFI_ERROR (State->Disk->Read (State->Disk, &Size, Buffer))) return 0;
  return Size == Length;
}

STATIC VOID *
ResolveDma (VOID *Context, UINT64 Address, size_t Length)
{
  VOID *Span = NULL;
  if (EFI_ERROR (Arm64TcgResolveSpan (((SmokeDiskContext *)Context)->Config, Address, Length, &Span))) return NULL;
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
  UINTN Steps = 0, RamPages = 1;
  UINT64 Start, Elapsed, GuestMicros = 0;
  ARM64_TCG_STATS Stats;
  OcMmioBus Bus;
  OcPl011 Uart;
  STATIC SmokeSerial Serial;
  SystemTable->BootServices->SetMem (&Serial, sizeof (Serial), 0);
  OcAvpRtc Rtc = { SmokeClock, &GuestMicros, 0, 0 };
  SmokeDiskContext Disk = { &Config, NULL, NULL, Bs, NULL, 0 };
  OcBdif Bdif = { ResolveDma, ReadSmokeDisk, &Disk };
  UINT32 Word = 0;
  VOID *Bytes;
#ifdef OC_AMBROSIA_BLOCK
  OpenSmokeBlock (&Disk);
#else
  Disk.Disk = OpenSmokeDisk (Bs);
#endif
  if (Disk.Disk || Disk.Block) RamPages = (UINTN)OC_AMBROSIA_RAM_MIB * 256;
  Status = Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, RamPages, &Ram);
  if (EFI_ERROR (Status)) goto Finish;
  Status = Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, 256, &Firmware);
  if (EFI_ERROR (Status)) goto Finish;
  Status = Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, 16, &ConfigPage);
  if (EFI_ERROR (Status)) goto Finish;
  Bs->SetMem ((VOID *)(UINTN)ConfigPage, 16 * EFI_PAGE_SIZE, 0);
  *(UINT32 *)((UINT8 *)(UINTN)ConfigPage + 4) = 1;
  *(UINT64 *)((UINT8 *)(UINTN)ConfigPage + 0x20) = RamPages * EFI_PAGE_SIZE;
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
  Config.GuestRamSize = RamPages * EFI_PAGE_SIZE;
  Bs->SetMem ((VOID *)(UINTN)Ram, Config.GuestRamSize, 0);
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
  Uart.output = SmokeSerialWrite;
  Uart.context = &Serial;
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
  while (Steps < OC_AMBROSIA_STEPS) {
    UINTN Remaining = OC_AMBROSIA_STEPS - Steps;
    UINT32 Limit = Remaining > 64 ? 64 : (UINT32)Remaining;
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, Limit, &Exit);
    if (Exit.InstructionCount > Limit) {
      Status = EFI_DEVICE_ERROR;
      break;
    }
    Steps += Exit.InstructionCount;
    GuestMicros += Exit.InstructionCount;
    Arm64TcgRuntimeAdvanceTimer (Runtime, Exit.InstructionCount);
    if (EFI_ERROR (Status) || Exit.InstructionCount == 0 ||
        Exit.Reason == Arm64TcgExitHalted) break;
  }
  Elapsed = ReadTsc () - Start;
  if (Serial.Count) SystemTable->ConOut->OutputString (SystemTable->ConOut, Serial.Text);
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
  if (Disk.Disk) Disk.Disk->Close (Disk.Disk);
  if (Disk.Bounce) Bs->FreePages ((EFI_PHYSICAL_ADDRESS)(UINTN)Disk.Bounce, Disk.BouncePages);
  if (Runtime != NULL) Arm64TcgRuntimeDestroy (&Runtime);
  if (ConfigPage) Bs->FreePages (ConfigPage, 16);
  if (Firmware) Bs->FreePages (Firmware, 256);
  if (Ram) Bs->FreePages (Ram, RamPages);
  return Status;
}
#endif
