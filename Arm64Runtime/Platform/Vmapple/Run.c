/*
 * Compose the VMApple devices and execute the firmware entry.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Run.h"

EFI_STATUS
OcVmappleRun(OcVmappleMachine *machine, CONST ARM64_TCG_RUNTIME_CONFIG *memory,
             CONST OcVmappleConfig *config, CONST OcVmappleHost *host,
             UINT64 instruction_limit, OcVmappleResult *result)
{
  ARM64_TCG_RUNTIME *runtime = NULL;
  OcEl1State el1 = {0};
  OcEl1Registers registers = {0};
  EFI_STATUS status, destroy_status;
  if (!machine || !memory || !config || !host || !result || !instruction_limit ||
      config->ram_size != memory->GuestRamSize ||
      memory->AuxRamBase != 0x100000 || memory->AuxRamSize != 0x100000 ||
      memory->ConfigRamBase != OC_VMAPPLE_CONFIG_BASE ||
      memory->ConfigRamSize != OC_VMAPPLE_CONFIG_SIZE ||
      memory->GuestRamBase != 0x100000000ULL)
    return EFI_INVALID_PARAMETER;
  *result = (OcVmappleResult){0};
  status = Arm64TcgValidateConfig(memory);
  if (EFI_ERROR(status)) return status;
  if (!OcVmappleConfigInit(memory->ConfigRam, (size_t)memory->ConfigRamSize, config))
    return EFI_INVALID_PARAMETER;
  status = Arm64TcgRuntimeCreate(memory, &runtime);
  if (EFI_ERROR(status)) return status;
  status = Arm64TcgRuntimeSetEl1(runtime, &el1);
  if (EFI_ERROR(status)) goto Finish;
  status = Arm64TcgRuntimeSetSystem(runtime, &registers);
  if (EFI_ERROR(status)) goto Finish;
  status = OcVmappleMachineAttach(machine, runtime, memory, host);
  if (EFI_ERROR(status)) goto Finish;
  result->cpu.Pc = memory->AuxRamBase;
  result->cpu.Pstate = 0x3c5;
  while (result->instructions < instruction_limit) {
    UINT64 remaining = instruction_limit - result->instructions;
    UINT32 limit = remaining > 64 ? 64 : (UINT32)remaining;
    status = Arm64TcgRuntimeRunBlock(runtime, &result->cpu, limit, &result->last_exit);
    if (EFI_ERROR(status)) goto Finish;
    if (result->last_exit.InstructionCount > limit) {
      status = EFI_DEVICE_ERROR;
      goto Finish;
    }
    result->instructions += result->last_exit.InstructionCount;
    Arm64TcgRuntimeAdvanceTimer(runtime, result->last_exit.InstructionCount);
    if (!result->last_exit.InstructionCount ||
        (result->last_exit.Reason != Arm64TcgExitBlockComplete &&
         result->last_exit.Reason != Arm64TcgExitInstructionLimit)) {
      status = EFI_UNSUPPORTED;
      goto Finish;
    }
  }
  status = EFI_TIMEOUT;
Finish:
  Arm64TcgRuntimeGetStats(runtime, &result->stats);
  destroy_status = Arm64TcgRuntimeDestroy(&runtime);
  return EFI_ERROR(destroy_status) ? destroy_status : status;
}
