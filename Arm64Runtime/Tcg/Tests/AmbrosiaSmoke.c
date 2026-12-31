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
#include "../../Platform/Vmapple/Run.h"
#include "../../Platform/Vmapple/EfiBlock.h"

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
  return *(UINT64 *)Context / 24;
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
  EFI_FILE_PROTOCOL *Disk;
  EFI_BLOCK_IO_PROTOCOL *Block;
  EFI_BOOT_SERVICES *Bs;
  VOID *Bounce;
  UINTN BouncePages;
  OcVmappleEfiDisk BlockDisk;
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
    State->BouncePages = 256;
    EFI_PHYSICAL_ADDRESS Address = 0;
    if (EFI_ERROR (Bs->AllocatePages (AllocateAnyPages, EfiLoaderData, State->BouncePages, &Address)))
      State->Block = NULL;
    else {
      State->Bounce = (VOID *)(UINTN)Address;
      if (EFI_ERROR (OcVmappleEfiDiskInit (&State->BlockDisk, State->Block, NULL,
                                          State->Bounce, State->BouncePages * EFI_PAGE_SIZE))) {
        State->Block = NULL;
      }
    }
  }
}

#endif

STATIC int
ReadSmokeDisk (VOID *Context, unsigned Disk, UINT64 Offset, VOID *Buffer, size_t Length)
{
  SmokeDiskContext *State = Context;
  UINTN Size = Length;
  if (Disk != 0) return 0;
  if (State->Block) return OcVmappleEfiDiskRead (&State->BlockDisk, Disk, Offset, Buffer, Length);
  if (!State->Disk) return 0;
  if (EFI_ERROR (State->Disk->SetPosition (State->Disk, Offset))) return 0;
  if (EFI_ERROR (State->Disk->Read (State->Disk, &Size, Buffer))) return 0;
  return Size == Length;
}


EFI_STATUS
EFIAPI
Arm64TcgAmbrosiaSmoke (EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_BOOT_SERVICES *Bs = SystemTable->BootServices;
  EFI_PHYSICAL_ADDRESS Ram = 0, Firmware = 0, ConfigPage = 0;
  ARM64_TCG_RUNTIME_CONFIG Config;
  OcVmappleResult Result = {0};
  EFI_STATUS Status;
  UINTN RamPages = 1;
  UINT64 Start, Elapsed;
  STATIC OcVmappleMachine Machine;
  STATIC SmokeSerial Serial;
  SystemTable->BootServices->SetMem (&Serial, sizeof (Serial), 0);
  SmokeDiskContext Disk = { .Bs = Bs };
  OcVmappleHost Host = { ReadSmokeDisk, &Disk, SmokeClock, &Result.instructions, SmokeSerialWrite, &Serial };
  OcVmappleConfig MachineConfig = { 0, 0, 1, 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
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
  MachineConfig.ram_size = RamPages * EFI_PAGE_SIZE;
  Bs->SetMem ((VOID *)(UINTN)Firmware, 256 * EFI_PAGE_SIZE, 0);
  Bs->CopyMem ((VOID *)(UINTN)Firmware, (VOID *)mAmbrosia, sizeof (mAmbrosia));
  Bs->SetMem (&Config, sizeof (Config), 0);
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
  Start = ReadTsc ();
  Status = OcVmappleRun (&Machine, &Config, &MachineConfig, &Host,
                         OC_AMBROSIA_STEPS, &Result);
  Elapsed = ReadTsc () - Start;
  if (!Result.instructions || (EFI_ERROR (Status) && Status != EFI_TIMEOUT && Status != EFI_UNSUPPORTED)) goto Finish;
  if (Serial.Count) SystemTable->ConOut->OutputString (SystemTable->ConOut, Serial.Text);
  if (!EFI_ERROR (Arm64TcgResolveSpan (&Config, Result.cpu.Pc, 4, &Bytes)))
    Word = *(UINT32 *)Bytes;
  CHAR16 Message[] = L"Ambrosia probe steps=00000000 pc=0000000000000000 opcode=00000000 exit=00\r\n";
  PrintHex (Message + 21, Result.instructions, 8);
  PrintHex (Message + 33, Result.cpu.Pc, 16);
  PrintHex (Message + 57, Word, 8);
  PrintHex (Message + 71, Result.last_exit.Reason, 2);
  SystemTable->ConOut->OutputString (SystemTable->ConOut, Message);
  CHAR16 Metrics[] = L"Ambrosia metrics tsc=0000000000000000 translations=0000000000000000 hits=0000000000000000\r\n";
  PrintHex (Metrics + 21, Elapsed, 16);
  PrintHex (Metrics + 51, Result.stats.Translations, 16);
  PrintHex (Metrics + 73, Result.stats.CacheHits, 16);
  SystemTable->ConOut->OutputString (SystemTable->ConOut, Metrics);
  CHAR16 DiskMetrics[] = L"VMApple BDIF reads=0000000000000000 failures=0000000000000000\r\n";
  PrintHex (DiskMetrics + 19, Machine.DiskReads, 16);
  PrintHex (DiskMetrics + 45, Machine.DiskFailures, 16);
  SystemTable->ConOut->OutputString (SystemTable->ConOut, DiskMetrics);
  if (Result.last_exit.Reason == Arm64TcgExitMemoryFault) {
    CHAR16 Fault[] = L"Ambrosia memory fault=0000000000000000 x9=0000000000000000\r\n";
    PrintHex (Fault + 22, Result.last_exit.Far, 16);
    PrintHex (Fault + 42, Result.cpu.X[9], 16);
    SystemTable->ConOut->OutputString (SystemTable->ConOut, Fault);
  }
  if ((Disk.Block || Disk.Disk) && OC_AMBROSIA_STEPS >= 65536 &&
      Machine.DiskReads == Machine.DiskFailures) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL Ambrosia disk read\r\n");
    Status = EFI_DEVICE_ERROR;
    goto Finish;
  }
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS Ambrosia probe complete\r\n");
  // A bounded diagnostic stop is expected while the machine remains partial.
  Status = EFI_SUCCESS;
Finish:
  if (Disk.Disk) Disk.Disk->Close (Disk.Disk);
  if (Disk.Bounce) Bs->FreePages ((EFI_PHYSICAL_ADDRESS)(UINTN)Disk.Bounce, Disk.BouncePages);
  if (ConfigPage) Bs->FreePages (ConfigPage, 16);
  if (Firmware) Bs->FreePages (Firmware, 256);
  if (Ram) Bs->FreePages (Ram, RamPages);
  return Status;
}
#endif
