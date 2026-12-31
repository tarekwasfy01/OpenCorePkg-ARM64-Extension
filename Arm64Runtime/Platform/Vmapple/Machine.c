/*
 * VMApple single-CPU device map from steelbrain's pinned QEMU fork.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Machine.h"
#include "../Mmio/VmappleDoorbell.h"
#include "../../Tcg/GuestMemory.h"

/* Ambrosia's request and status slots live in writable firmware RAM.
 * Resolve only the machine's explicitly mapped guest windows.
 */
static void *
Resolve(void *context, uint64_t address, size_t length)
{
  OcVmappleMachine *machine = context;
  VOID *span = NULL;
  if (EFI_ERROR(Arm64TcgResolveSpan(&machine->Memory, address, length, &span))) return NULL;
  return span;
}

static int
ReadDisk(void *context, unsigned disk, uint64_t offset, void *buffer, size_t length)
{
  OcVmappleMachine *machine = context;
  int result;
  ++machine->DiskReads;
  result = machine->Host.read_disk &&
    machine->Host.read_disk(machine->Host.disk_context, disk, offset, buffer, length);
  if (!result) ++machine->DiskFailures;
  return result;
}

EFI_STATUS
OcVmappleMachineAttach(OcVmappleMachine *machine, ARM64_TCG_RUNTIME *runtime,
                       const ARM64_TCG_RUNTIME_CONFIG *memory, const OcVmappleHost *host)
{
  EFI_STATUS status;
  if (!machine || !runtime || !memory || !host || !host->microseconds ||
      memory->GuestRamBase != 0x100000000ULL || memory->AuxRamBase != 0x100000 ||
      memory->ConfigRamBase != OC_VMAPPLE_CONFIG_BASE ||
      memory->AuxRamSize != 0x100000 || memory->ConfigRamSize != OC_VMAPPLE_CONFIG_SIZE)
    return EFI_INVALID_PARAMETER;
  machine->DiskReads = machine->DiskFailures = 0;
  machine->Memory = *memory;
  machine->Host = *host;
  OcMmioInit(&machine->Bus);
  OcGicInit(&machine->Gic);
  OcPl011Init(&machine->Uart);
  machine->Uart.output = host->serial_write;
  machine->Uart.context = host->serial_context;
  machine->Rtc.microseconds = host->microseconds;
  machine->Rtc.context = host->clock_context;
  machine->Rtc.reg18 = machine->Rtc.reg20 = 0;
  machine->Disk.resolve = Resolve;
  machine->Disk.read_disk = ReadDisk;
  machine->Disk.context = machine;
  if (!OcMmioRegister(&machine->Bus, 0x10000000, 0x10000, OcGicDistributor, &machine->Gic) ||
      !OcMmioRegister(&machine->Bus, 0x10010000, 0x400000, OcGicRedistributor, &machine->Gic) ||
      !OcMmioRegister(&machine->Bus, 0x20010000, 0x10000, OcPl011Access, &machine->Uart) ||
      !OcMmioRegister(&machine->Bus, 0x30000000, 0x200000, OcBdifAccess, &machine->Disk) ||
      !OcMmioRegister(&machine->Bus, 0x30240000, 0x1000, OcAvpRtcAccess, &machine->Rtc) ||
      !OcMmioRegister(&machine->Bus, 0x4ffff8, 8, OcVmappleDoorbell, NULL))
    return EFI_INVALID_PARAMETER;
  status = Arm64TcgRuntimeSetTimer(runtime, 24000000);
  if (EFI_ERROR(status)) return status;
  status = Arm64TcgRuntimeSetVmappleCalls(runtime, TRUE);
  if (EFI_ERROR(status)) return status;
  status = Arm64TcgRuntimeSetGic(runtime, &machine->Gic);
  if (EFI_ERROR(status)) return status;
  status = Arm64TcgRuntimeSetMmio(runtime, &machine->Bus);
  if (EFI_ERROR(status)) {
    Arm64TcgRuntimeSetGic(runtime, NULL);
    return status;
  }
  return EFI_SUCCESS;
}
