/** @file
  SPDX-License-Identifier: BSD-3-Clause
**/

#ifndef OC_ARM64_BOOT_H
#define OC_ARM64_BOOT_H

#include <Uefi.h>
#include <Protocol/SimpleFileSystem.h>

//
// PE/COFF file offsets. Read the common headers as bytes, independently
// of the PE/COFF loader selected by the firmware build.
//
#define OC_DOS_PE_OFFSET          0x3C
#define OC_PE_MACHINE_OFFSET      4
#define OC_PE_OPTIONAL_SIZE       20
#define OC_PE_OPTIONAL_OFFSET     24
#define OC_PE_SUBSYSTEM_OFFSET    (OC_PE_OPTIONAL_OFFSET + 68)

STATIC
UINT16
OcArm64ReadLe16 (
  IN CONST UINT8  *Bytes
  )
{
  return (UINT16)(Bytes[0] | ((UINT16)Bytes[1] << 8));
}

//
// This probe only selects an execution path. The provider must validate
// and load the complete image under its own guest boot policy.
//
STATIC
BOOLEAN
OcIsArm64EfiImage (
  IN EFI_FILE_PROTOCOL  *File
  )
{
  UINT8       Dos[64];
  UINT8       Pe[OC_PE_SUBSYSTEM_OFFSET + sizeof (UINT16)];
  UINT32      PeOffset;
  UINTN       Size;
  EFI_STATUS  Status;

  Size   = sizeof (Dos);
  Status = File->Read (File, &Size, Dos);
  if (EFI_ERROR (Status) || (Size != sizeof (Dos)) ||
      (Dos[0] != 'M') || (Dos[1] != 'Z')) {
    return FALSE;
  }

  PeOffset = OcArm64ReadLe16 (&Dos[OC_DOS_PE_OFFSET]) |
             ((UINT32)OcArm64ReadLe16 (&Dos[OC_DOS_PE_OFFSET + 2]) << 16);
  if ((PeOffset < sizeof (Dos)) || (PeOffset > MAX_INT32)) {
    return FALSE;
  }

  Status = File->SetPosition (File, PeOffset);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  Size   = sizeof (Pe);
  Status = File->Read (File, &Size, Pe);
  return !EFI_ERROR (Status) && (Size == sizeof (Pe)) &&
         (Pe[0] == 'P') && (Pe[1] == 'E') && (Pe[2] == 0) && (Pe[3] == 0) &&
         (OcArm64ReadLe16 (&Pe[OC_PE_MACHINE_OFFSET]) == 0xAA64) &&
         (OcArm64ReadLe16 (&Pe[OC_PE_OPTIONAL_SIZE]) >= sizeof (Pe) - OC_PE_OPTIONAL_OFFSET) &&
         (OcArm64ReadLe16 (&Pe[OC_PE_OPTIONAL_OFFSET]) == 0x20B) &&
         (OcArm64ReadLe16 (&Pe[OC_PE_SUBSYSTEM_OFFSET]) == 10);
}

#endif
