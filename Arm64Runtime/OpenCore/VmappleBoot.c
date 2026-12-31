/*
 * OpenCore to VMApple firmware handoff.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "VmappleBoot.h"
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/BlockIo.h>
#include <Protocol/Rng.h>
#include <Library/DevicePathLib.h>
#include "../Platform/Vmapple/Run.h"
#include "../Platform/Vmapple/EfiBlock.h"

typedef struct {
  OcVmappleEfiDisk root;
  EFI_FILE_PROTOCOL *aux;
  UINT64 aux_size;
} VM_DISKS;

typedef struct {
  EFI_SYSTEM_TABLE *system;
  CHAR16 text[128];
  UINTN count;
} VM_CONSOLE;

static int
AsciiPath(CONST CHAR8 *src, CHAR16 dst[256])
{
  UINTN i;
  if (!src || src[0] != '\\') return 0;
  for (i = 0; i < 255 && src[i]; ++i) {
    if ((UINT8)src[i] > 127 || src[i] == '/' ||
        (src[i] == '.' && src[i + 1] == '.')) return 0;
    dst[i] = (UINT8)src[i];
  }
  if (src[i]) return 0;
  dst[i] = 0;
  return i > 1;
}

/* Require an actual whole-disk device-path prefix followed by an HD node.
 * Ambiguous or synthetic paths must never select an unrelated host disk.
 */
static EFI_STATUS
RootDisk(EFI_BOOT_SERVICES *bs, CONST EFI_DEVICE_PATH_PROTOCOL *selected,
         EFI_BLOCK_IO_PROTOCOL **out)
{
  EFI_GUID block_guid = EFI_BLOCK_IO_PROTOCOL_GUID;
  EFI_GUID path_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
  EFI_HANDLE *handles = NULL;
  UINTN count = 0, best = 0, selected_size;
  EFI_STATUS status;
  *out = NULL;
  if (!selected || !IsDevicePathValid(selected, 4096)) return EFI_INVALID_PARAMETER;
  selected_size = GetDevicePathSize(selected);
  status = bs->LocateHandleBuffer(ByProtocol, &block_guid, NULL, &count, &handles);
  if (EFI_ERROR(status)) return status;
  for (UINTN i = 0; i < count; ++i) {
    EFI_BLOCK_IO_PROTOCOL *io;
    EFI_DEVICE_PATH_PROTOCOL *path;
    UINTN prefix;
    if (EFI_ERROR(bs->HandleProtocol(handles[i], &block_guid, (VOID **)&io)) ||
        !io->Media || !io->Media->MediaPresent || io->Media->LogicalPartition ||
        EFI_ERROR(bs->HandleProtocol(handles[i], &path_guid, (VOID **)&path)) ||
        !IsDevicePathValid(path, 4096)) continue;
    prefix = GetDevicePathSize(path) - END_DEVICE_PATH_LENGTH;
    if (prefix <= best || prefix + sizeof(EFI_DEVICE_PATH_PROTOCOL) > selected_size) continue;
    UINTN j;
    for (j = 0; j < prefix && ((UINT8 *)path)[j] == ((CONST UINT8 *)selected)[j]; ++j) {}
    if (j != prefix) continue;
    CONST EFI_DEVICE_PATH_PROTOCOL *next = (CONST EFI_DEVICE_PATH_PROTOCOL *)((CONST UINT8 *)selected + prefix);
    if (DevicePathType(next) != MEDIA_DEVICE_PATH || DevicePathSubType(next) != MEDIA_HARDDRIVE_DP) continue;
    best = prefix;
    *out = io;
  }
  bs->FreePool(handles);
  return *out ? EFI_SUCCESS : EFI_NOT_FOUND;
}

static int
ReadDisk(VOID *context, unsigned disk, UINT64 offset, VOID *buffer, size_t length)
{
  VM_DISKS *disks = context;
  UINTN size = length;
  if (disk == 0) return OcVmappleEfiDiskRead(&disks->root, 0, offset, buffer, length);
  if (disk != 1 || !disks->aux || offset > disks->aux_size ||
      length > disks->aux_size - offset) return 0;
  if (EFI_ERROR(disks->aux->SetPosition(disks->aux, offset)) ||
      EFI_ERROR(disks->aux->Read(disks->aux, &size, buffer))) return 0;
  return size == length;
}

static UINT64
Clock(VOID *context)
{
  EFI_SYSTEM_TABLE *system = context;
  EFI_TIME t;
  UINT64 days = 0;
  static CONST UINT8 months[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  if (EFI_ERROR(system->RuntimeServices->GetTime(&t, NULL)) ||
      t.Year < 1970 || t.Year > 9999 || t.Month < 1 || t.Month > 12 ||
      t.Day < 1 || t.Day > 31) return 0;
  for (UINTN y = 1970; y < t.Year; ++y)
    days += 365 + ((y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 1 : 0);
  for (UINTN m = 1; m < t.Month; ++m)
    days += months[m-1] + ((m == 2 && t.Year % 4 == 0 &&
                            (t.Year % 100 != 0 || t.Year % 400 == 0)) ? 1 : 0);
  days += t.Day - 1;
  return (((days * 24 + t.Hour) * 60 + t.Minute) * 60 + t.Second) * 1000000ULL +
         t.Nanosecond / 1000;
}

static VOID
Flush(VM_CONSOLE *console)
{
  if (console->count && console->system->ConOut) {
    console->text[console->count] = 0;
    console->system->ConOut->OutputString(console->system->ConOut, console->text);
  }
  console->count = 0;
}

static VOID
Serial(VOID *context, UINT8 byte)
{
  VM_CONSOLE *console = context;
  console->text[console->count++] = byte < 128 ? byte : '?';
  if (byte == '\n' || console->count == 127) Flush(console);
}

EFI_STATUS
OcArm64StartVmapple(EFI_SYSTEM_TABLE *system, EFI_HANDLE image,
                    CONST EFI_DEVICE_PATH_PROTOCOL *selected,
                    CONST OC_ARM64_VMAPPLE_OPTIONS *options)
{
  EFI_BOOT_SERVICES *bs = system->BootServices;
  EFI_GUID loaded_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
  EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
  EFI_LOADED_IMAGE_PROTOCOL *loaded;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs;
  EFI_FILE_PROTOCOL *root = NULL;
  EFI_BLOCK_IO_PROTOCOL *disk;
  EFI_DEVICE_PATH_PROTOCOL *firmware_path = NULL;
  VOID *firmware = NULL, *machine_buffer = NULL;
  UINTN firmware_size = 0;
  EFI_PHYSICAL_ADDRESS ram = 0, code = 0, config = 0, bounce = 0;
  UINTN pages;
  CHAR16 fw_name[256], aux_name[256];
  VM_DISKS disks = {0};
  VM_CONSOLE console = {0};
  ARM64_TCG_RUNTIME_CONFIG memory = {0};
  OcVmappleConfig cfg = {0};
  OcVmappleHost host;
  OcVmappleResult result = {0};
  EFI_STATUS status = EFI_INVALID_PARAMETER;
  if (!options || options->MemoryMiB < 512 || options->MemoryMiB > 32768 ||
      !options->InstructionLimit || options->InstructionLimit > 100000000000ULL || !AsciiPath(options->FirmwarePath, fw_name) ||
      !AsciiPath(options->AuxPath, aux_name)) return status;
  pages = (UINTN)options->MemoryMiB * 256;
  status = bs->HandleProtocol(image, &loaded_guid, (VOID **)&loaded);
  if (EFI_ERROR(status) || !loaded->DeviceHandle) return EFI_NOT_FOUND;
  status = RootDisk(bs, selected, &disk);
  if (EFI_ERROR(status)) return status;
  firmware_path = FileDevicePath(loaded->DeviceHandle, fw_name);
  if (!firmware_path) return EFI_OUT_OF_RESOURCES;
  status = OcArm64ReadAuthenticatedImage(firmware_path, &firmware, &firmware_size);
  if (EFI_ERROR(status)) goto Finish;
  if (!firmware_size || firmware_size > 0x100000) { status = EFI_BAD_BUFFER_SIZE; goto Finish; }
  status = bs->HandleProtocol(loaded->DeviceHandle, &fs_guid, (VOID **)&fs);
  if (EFI_ERROR(status)) goto Finish;
  status = fs->OpenVolume(fs, &root);
  if (EFI_ERROR(status)) goto Finish;
  status = root->Open(root, &disks.aux, aux_name, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR(status)) goto Finish;
  status = disks.aux->SetPosition(disks.aux, MAX_UINT64);
  if (!EFI_ERROR(status)) status = disks.aux->GetPosition(disks.aux, &disks.aux_size);
  if (EFI_ERROR(status) || !disks.aux_size) { status = EFI_BAD_BUFFER_SIZE; goto Finish; }
  status = bs->AllocatePages(AllocateAnyPages, EfiLoaderData, 256, &bounce);
  if (EFI_ERROR(status)) goto Finish;
  status = OcVmappleEfiDiskInit(&disks.root, disk, NULL, (VOID *)(UINTN)bounce, 0x100000);
  if (EFI_ERROR(status)) goto Finish;
  status = bs->AllocatePages(AllocateAnyPages, EfiLoaderData, pages, &ram);
  if (EFI_ERROR(status)) goto Finish;
  status = bs->AllocatePages(AllocateAnyPages, EfiLoaderData, 256, &code);
  if (EFI_ERROR(status)) goto Finish;
  status = bs->AllocatePages(AllocateAnyPages, EfiLoaderData, 16, &config);
  if (EFI_ERROR(status)) goto Finish;
  status = bs->AllocatePool(EfiLoaderData, sizeof(OcVmappleMachine), &machine_buffer);
  if (EFI_ERROR(status)) goto Finish;
  bs->SetMem((VOID *)(UINTN)ram, pages * EFI_PAGE_SIZE, 0);
  bs->SetMem((VOID *)(UINTN)code, 0x100000, 0);
  bs->CopyMem((VOID *)(UINTN)code, firmware, firmware_size);
  memory.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  memory.StructureSize = sizeof(memory);
  memory.GuestRam = (VOID *)(UINTN)ram;
  memory.GuestRamBase = 0x100000000ULL;
  memory.GuestRamSize = (UINT64)pages * EFI_PAGE_SIZE;
  memory.AuxRam = (VOID *)(UINTN)code;
  memory.AuxRamBase = 0x100000;
  memory.AuxRamSize = 0x100000;
  memory.ConfigRam = (VOID *)(UINTN)config;
  memory.ConfigRamBase = OC_VMAPPLE_CONFIG_BASE;
  memory.ConfigRamSize = OC_VMAPPLE_CONFIG_SIZE;
  memory.CodeCachePageCount = 64;
  cfg.ram_size = memory.GuestRamSize;
  cfg.cpu_count = 1;
  cfg.ecid = options->Ecid;
  cfg.random_seed = options->RandomSeed;
  cfg.serial = options->Serial && *options->Serial ? options->Serial : NULL;
  cfg.region = options->Region && *options->Region ? options->Region : NULL;
  cfg.model = options->Model && *options->Model ? options->Model : NULL;
  cfg.soc = options->SocName && *options->SocName ? options->SocName : NULL;
  if (!cfg.random_seed) {
    EFI_GUID rng_guid = EFI_RNG_PROTOCOL_GUID;
    EFI_RNG_PROTOCOL *rng;
    status = bs->LocateProtocol(&rng_guid, NULL, (VOID **)&rng);
    if (EFI_ERROR(status)) goto Finish;
    status = rng->GetRNG(rng, NULL, sizeof(cfg.random_seed), (UINT8 *)&cfg.random_seed);
    if (EFI_ERROR(status)) goto Finish;
  }
  console.system = system;
  host.read_disk = ReadDisk; host.disk_context = &disks;
  host.microseconds = Clock; host.clock_context = system;
  host.serial_write = Serial; host.serial_context = &console;
  status = OcVmappleRun(machine_buffer, &memory, &cfg, &host, options->InstructionLimit, &result);
  Flush(&console);
Finish:
  if (machine_buffer) bs->FreePool(machine_buffer);
  if (config) bs->FreePages(config, 16);
  if (code) bs->FreePages(code, 256);
  if (ram) bs->FreePages(ram, pages);
  if (bounce) bs->FreePages(bounce, 256);
  if (disks.aux) disks.aux->Close(disks.aux);
  if (root) root->Close(root);
  if (firmware) bs->FreePool(firmware);
  if (firmware_path) bs->FreePool(firmware_path);
  return status;
}
