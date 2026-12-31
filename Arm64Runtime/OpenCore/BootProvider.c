/* OpenCore ARM64 boot protocol provider.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <Uefi.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/Security2.h>
#include <Protocol/DevicePath.h>
#include "../../Include/Acidanthera/Protocol/OcArm64Boot.h"
#include "../Loader/Arm64EfiRunner.h"
#include "VmappleBoot.h"

STATIC EFI_BOOT_SERVICES *mBs;
STATIC EFI_SYSTEM_TABLE *mSystem;
STATIC EFI_HANDLE mImageHandle;
STATIC EFI_GUID mBootGuid = OC_ARM64_BOOT_GUID;

/* Accept the file path node emitted by OpenCore's removable entry scanner. */
EFI_STATUS
OcArm64ReadAuthenticatedImage (CONST EFI_DEVICE_PATH_PROTOCOL *Path, VOID **Buffer, UINTN *Size)
{
  EFI_GUID FsGuid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
  EFI_GUID SecurityGuid = EFI_SECURITY2_ARCH_PROTOCOL_GUID;
  EFI_DEVICE_PATH_PROTOCOL *Remaining = (EFI_DEVICE_PATH_PROTOCOL *)Path;
  EFI_HANDLE Volume;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_SECURITY2_ARCH_PROTOCOL *Security;
  EFI_FILE_PROTOCOL *Root = NULL, *File = NULL;
  UINT64 Length;
  EFI_STATUS Status;
  UINTN NodeSize;

  *Buffer = NULL;
  *Size = 0;
  Status = mBs->LocateDevicePath (&FsGuid, &Remaining, &Volume);
  if (EFI_ERROR (Status)) return Status;
  NodeSize = Remaining->Length[0] | ((UINTN)Remaining->Length[1] << 8);
  if (Remaining->Type != MEDIA_DEVICE_PATH || Remaining->SubType != MEDIA_FILEPATH_DP ||
      NodeSize < OFFSET_OF (FILEPATH_DEVICE_PATH, PathName) + sizeof (CHAR16) ||
      (NodeSize - OFFSET_OF (FILEPATH_DEVICE_PATH, PathName)) % sizeof (CHAR16) ||
      *(CHAR16 *)((UINT8 *)Remaining + NodeSize - sizeof (CHAR16)) != 0)
    return EFI_UNSUPPORTED;
  Status = mBs->HandleProtocol (Volume, &FsGuid, (VOID **)&Fs);
  if (EFI_ERROR (Status)) return Status;
  Status = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status)) return Status;
  Status = Root->Open (Root, &File, ((FILEPATH_DEVICE_PATH *)Remaining)->PathName, EFI_FILE_MODE_READ, 0);
  Root->Close (Root);
  if (EFI_ERROR (Status)) return Status;
  Status = File->SetPosition (File, MAX_UINT64);
  if (!EFI_ERROR (Status)) Status = File->GetPosition (File, &Length);
  if (EFI_ERROR (Status) || !Length || Length > 64 * 1024 * 1024) {
    File->Close (File);
    return EFI_BAD_BUFFER_SIZE;
  }
  Status = mBs->AllocatePool (EfiLoaderData, (UINTN)Length, Buffer);
  if (!EFI_ERROR (Status)) {
    *Size = (UINTN)Length;
    Status = File->SetPosition (File, 0);
    if (!EFI_ERROR (Status)) Status = File->Read (File, Size, *Buffer);
    if (!EFI_ERROR (Status) && *Size != Length) Status = EFI_END_OF_FILE;
  }
  File->Close (File);
  if (!EFI_ERROR (Status)) {
    /* Use the platform image authentication policy on the exact bytes executed. */
    Status = mBs->LocateProtocol (&SecurityGuid, NULL, (VOID **)&Security);
    if (!EFI_ERROR (Status)) Status = Security->FileAuthentication (Security, Path, *Buffer, *Size, FALSE);
  }
  if (EFI_ERROR (Status) && *Buffer) {
    mBs->FreePool (*Buffer);
    *Buffer = NULL;
    *Size = 0;
  }
  return Status;
}

/* Forward bounded guest UTF-16 output to the host console. */
STATIC VOID
ConsoleWrite (VOID *Context, CONST UINT16 *Text, size_t Length)
{
  EFI_SYSTEM_TABLE *System = Context;
  CHAR16 Buffer[128];
  while (Length && System->ConOut) {
    UINTN Count = Length > 127 ? 127 : Length;
    for (UINTN I = 0; I < Count; ++I) Buffer[I] = Text[I];
    Buffer[Count] = 0;
    System->ConOut->OutputString (System->ConOut, Buffer);
    Text += Count;
    Length -= Count;
  }
}

STATIC EFI_STATUS EFIAPI
Start (OC_ARM64_BOOT_PROTOCOL *This, EFI_HANDLE Parent,
       CONST EFI_DEVICE_PATH_PROTOCOL *Path, CONST CHAR8 *Arguments OPTIONAL)
{
  VOID *Image = NULL;
  UINTN Size = 0;
  EFI_PHYSICAL_ADDRESS Ram = 0;
  EFI_STATUS Status;
  UINT64 GuestStatus;
  OC_ARM64_EFI_RUN Run = {0};
  CONST UINTN Pages = 16384;
  (void)This; (void)Parent;
  if (!Path) return EFI_INVALID_PARAMETER;
  Status = OcArm64ReadAuthenticatedImage (Path, &Image, &Size);
  if (EFI_ERROR (Status)) return Status;
  Status = mBs->AllocatePages (AllocateAnyPages, EfiLoaderData, Pages, &Ram);
  if (EFI_ERROR (Status)) goto Finish;
  mBs->SetMem ((VOID *)(UINTN)Ram, Pages * EFI_PAGE_SIZE, 0);
  Run.Memory.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  Run.Memory.StructureSize = sizeof (Run.Memory);
  Run.Memory.GuestRam = (VOID *)(UINTN)Ram;
  Run.Memory.GuestRamBase = 0x100000;
  Run.Memory.GuestRamSize = Pages * EFI_PAGE_SIZE;
  Run.Memory.CodeCachePageCount = 64;
  Run.Image = Image;
  Run.ImageSize = Size;
  Run.Arguments = Arguments;
  Run.ConsoleSink = ConsoleWrite;
  Run.ConsoleContext = mSystem;
  Run.InstructionLimit = 1000000;
  Status = OcArm64RunEfi (&Run, &GuestStatus);
  if (!EFI_ERROR (Status)) Status = (EFI_STATUS)GuestStatus;
Finish:
  if (Ram) mBs->FreePages (Ram, Pages);
  mBs->FreePool (Image);
  return Status;
}

STATIC EFI_STATUS EFIAPI
StartVmapple (OC_ARM64_BOOT_PROTOCOL *This, EFI_HANDLE Parent,
              CONST EFI_DEVICE_PATH_PROTOCOL *Path, CONST OC_ARM64_VMAPPLE_OPTIONS *Options)
{
  (VOID)This;
  (VOID)Parent;
  return OcArm64StartVmapple (mSystem, mImageHandle, Path, Options);
}

STATIC OC_ARM64_BOOT_PROTOCOL mProtocol = {
  OC_ARM64_BOOT_REVISION, sizeof (OC_ARM64_BOOT_PROTOCOL), Start, StartVmapple
};

EFI_STATUS EFIAPI
Arm64BootProviderEntry (EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
  mImageHandle = ImageHandle;
  mSystem = SystemTable;
  mBs = SystemTable->BootServices;
  return mBs->InstallProtocolInterface (&ImageHandle, &mBootGuid, EFI_NATIVE_INTERFACE, &mProtocol);
}

/** Install once when linked directly into OpenCore. */
EFI_STATUS
OcArm64InstallBootProvider (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  VOID *Existing;
  EFI_STATUS Status;

  Status = SystemTable->BootServices->LocateProtocol (&mBootGuid, NULL, &Existing);
  if (!EFI_ERROR (Status)) {
    return EFI_SUCCESS;
  }

  return Arm64BootProviderEntry (ImageHandle, SystemTable);
}
