/** @file
  Exercise stage-1 resolution against EFI-allocated guest RAM.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "../GuestVirtualMemory.h"
#include "../GuestMemory.h"
#include "../../Bridge/Arm64HostBridge.h"
#include "../../Platform/Mmio/VmappleDoorbell.h"
#include "../../Efi/Console.h"
#include "../../Efi/BootServices.h"

STATIC int
CountDoorbell (void *Context, uint64_t Offset, unsigned Size, int Write, uint64_t *Value)
{
  UINTN *Count = Context;
  ++*Count;
  return OcVmappleDoorbell (NULL, Offset, Size, Write, Value);
}

STATIC_ASSERT (sizeof (EFI_BOOT_SERVICES) == OC_EFI_BOOT_TABLE_SIZE, "Boot services layout");
STATIC_ASSERT (OFFSET_OF (EFI_BOOT_SERVICES, GetMemoryMap) == 56, "GetMemoryMap offset");
STATIC_ASSERT (OFFSET_OF (EFI_BOOT_SERVICES, ExitBootServices) == 232, "ExitBootServices offset");
STATIC_ASSERT (OFFSET_OF (EFI_SYSTEM_TABLE, BootServices) == 96, "System table layout");

UINTN mConsoleTestStage;

STATIC VOID
ConsoleSink (void *Context, const uint16_t *Text, size_t Length)
{
  UINTN *Calls = Context;
  if (Length == 2 && Text[0] == 'O' && Text[1] == 'K') ++*Calls;
}

EFI_STATUS
EFIAPI
Arm64TcgTestVirtualMemory (
  IN EFI_BOOT_SERVICES *Services
  )
{
  EFI_PHYSICAL_ADDRESS Ram = 0;
  EFI_PHYSICAL_ADDRESS Aux = 0;
  EFI_STATUS Status;
  ARM64_TCG_RUNTIME_CONFIG Memory;
  OcS1Config Translation = { 0, 12, 39, 0, 0, 0 };
  OcS1Result Result;
  UINT64 *Tables;
  VOID *Resolved;
  ARM64_TCG_RUNTIME *Runtime = NULL;
  ARM64_TCG_CPU_STATE Cpu;
  ARM64_TCG_EXIT Exit;
  CONST UINT32 Program[] = { 0xd2800542, 0xf9000002, 0xf9400001 };
  EFI_STATUS RunStatus;
  OcEl1State El1;
  ARM64_HOST_BRIDGE_CONTEXT Bridge;
  ARM64_HOST_BRIDGE_REQUEST_V1 *Request;
  ARM64_HOST_BRIDGE_RESPONSE_V1 *Response;

  Services->SetMem (&Memory, sizeof (Memory), 0);
  Services->SetMem (&Cpu, sizeof (Cpu), 0);
  Status = Services->AllocatePages (AllocateAnyPages, EfiLoaderData, 5, &Ram);
  if (EFI_ERROR (Status)) return Status;
  Services->SetMem ((VOID *)(UINTN)Ram, 5 * EFI_PAGE_SIZE, 0);
  Tables = (UINT64 *)(UINTN)Ram;
  Tables[0] = 0x1000 | 3;
  Tables[0x1000 / 8] = 0x2000 | 3;
  Tables[0x2000 / 8 + 1] = 0x3000 | 3 | (1 << 10) | (1 << 7);
  Memory.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  Memory.StructureSize = sizeof (Memory);
  Memory.GuestRam = (VOID *)(UINTN)Ram;
  Memory.GuestRamSize = 5 * EFI_PAGE_SIZE;
#ifdef OC_ARM64_QEMU_TCG
  Memory.CodeCachePageCount = 2;
#else
  Memory.CodeCachePageCount = 1;
#endif
  Status = EFI_DEVICE_ERROR;
  if ((Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1234, 8, OcS1Read,
                                  &Resolved, &Result) != EFI_SUCCESS) ||
      (Resolved != (UINT8 *)(UINTN)Ram + 0x3234) || (Result.level != 3) ||
      (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1234, 8, OcS1Write,
                                  &Resolved, &Result) != EFI_NO_MAPPING) ||
      (Resolved != NULL) || (Result.status != OcS1Permission) ||
      (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1fff, 2, OcS1Read,
                                  &Resolved, &Result) != EFI_BAD_BUFFER_SIZE) ||
      (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x2000, 1, OcS1Read,
                                  &Resolved, &Result) != EFI_NO_MAPPING) ||
      (Result.status != OcS1Translation)) {
    goto Finish;
  }
  Tables[0x2000 / 8 + 1] = 0x5000 | 3 | (1 << 10);
  if ((Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1000, 1, OcS1Read,
                                  &Resolved, &Result) != EFI_BAD_BUFFER_SIZE) ||
      (Result.status != OcS1Physical)) {
    goto Finish;
  }
  // Execute actual guest instructions with translated fetches and data spans.
  Tables[0x2000 / 8 + 1] = 0x3000 | 3 | (1 << 10);
  Tables[0x2000 / 8 + 2] = 0x4000 | 3 | (1 << 10);
  Services->CopyMem ((UINT8 *)(UINTN)Ram + 0x3000, (VOID *)Program, sizeof (Program));
  Memory.GuestRamSize = 5 * EFI_PAGE_SIZE;
  RunStatus = Arm64TcgRuntimeCreate (&Memory, &Runtime);
  if (EFI_ERROR (RunStatus) ||
      EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, &Translation, NULL))) {
    goto Finish;
  }
  Cpu.Pc = 0x1000;
  Cpu.X[0] = 0x2000;
  for (UINTN Index = 0; Index < 3; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if ((Cpu.Pc != 0x100c) || (Cpu.X[1] != 42) || (Tables[0x4000 / 8] != 42)) goto Finish;
  Tables[0x2000 / 8 + 1] |= (1ULL << 53);
  Cpu.Pc = 0x1000;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitMemoryFault ||
      Exit.Far != 0x1000) goto Finish;
  // SVC enters the lower-EL vector and ERET restores the saved frame.
  Services->SetMem (&El1, sizeof (El1), 0);
  El1.vbar = 0x1000;
  El1.sp_el1 = 0xdef0;
  if (EFI_ERROR (Arm64TcgRuntimeSetEl1 (Runtime, &El1))) goto Finish;
  ((UINT32 *)((UINT8 *)(UINTN)Ram + 0x3000))[0] = 0xd4024681; // SVC #0x1234
  ((UINT32 *)((UINT8 *)(UINTN)Ram + 0x3400))[0] = 0xd69f03e0; // ERET
  Tables[0x2000 / 8 + 1] &= ~(1ULL << 53);
  Cpu.Pc = 0x1000;
  Cpu.Sp = 0xabc0;
  Cpu.Pstate = 0xa0000000;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitGuestException ||
      Cpu.Pc != 0x1400 || Cpu.Sp != 0xdef0 || (Cpu.Pstate & 15) != 5 ||
      EFI_ERROR (Arm64TcgRuntimeGetEl1 (Runtime, &El1)) ||
      El1.elr != 0x1004 || El1.esr != ((0x15ULL << 26) | (1ULL << 25) | 0x1234))
    goto Finish;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Cpu.Pc != 0x1004 || Cpu.Sp != 0xabc0 ||
      Cpu.Pstate != 0xa0000000) goto Finish;
  // An asserted IRQ is held while masked and taken at the next block boundary.
  Cpu.Pc = 0x1000;
  Cpu.Sp = 0xabc0;
  Cpu.Pstate = 0x80;
  if (EFI_ERROR (Arm64TcgRuntimeSetIrq (Runtime, TRUE))) goto Finish;
  ((UINT32 *)((UINT8 *)(UINTN)Ram + 0x3000))[0] = 0xd503201f; // NOP
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Cpu.Pc != 0x1004 || Exit.InstructionCount != 1) goto Finish;
  Cpu.Pstate = 0;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitGuestException ||
      Exit.InstructionCount != 0 || Cpu.Pc != 0x1480 ||
      EFI_ERROR (Arm64TcgRuntimeGetEl1 (Runtime, &El1)) || El1.elr != 0x1004)
    goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetIrq (Runtime, FALSE))) goto Finish;
  // Exercise virtual timer system registers and its IRQ through guest instructions.
  if (EFI_ERROR (Arm64TcgRuntimeSetTimer (Runtime, 24000000))) goto Finish;
  UINT32 TimerProgram[] = {
    0xd53be000, // MRS X0, CNTFRQ_EL0
    0xd51be321, // MSR CNTV_CTL_EL0, X1
    0xd51be302, // MSR CNTV_TVAL_EL0, X2
    0xd53be043, // MRS X3, CNTVCT_EL0
    0xd53be324  // MRS X4, CNTV_CTL_EL0
  };
  Services->CopyMem ((UINT8 *)(UINTN)Ram + 0x3000, TimerProgram, sizeof (TimerProgram));
  Cpu.Pc = 0x1000;
  Cpu.Pstate = 0x85; // Mask IRQ while programming the timer.
  Cpu.X[1] = 1;
  Cpu.X[2] = 10;
  for (UINTN Index = 0; Index < 4; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if (Cpu.X[0] != 24000000 || Cpu.X[3] != 0 ||
      EFI_ERROR (Arm64TcgRuntimeAdvanceTimer (Runtime, 10))) goto Finish;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Cpu.X[4] != 5) goto Finish;
  Cpu.Pstate = 5;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitGuestException ||
      Cpu.Pc != 0x1280) goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetTimer (Runtime, 0))) goto Finish;
  // Execute HVC in the guest, then route its syndrome to the device bridge.
  ((UINT32 *)((UINT8 *)(UINTN)Ram + 0x3000))[0] = 0xd409e862; // HVC #0x4f43
  Cpu.Pc = 0x1000;
  Cpu.Pstate = 5;
  Cpu.X[0] = 0x4000;
  Cpu.X[1] = 0x4080;
  Request = (ARM64_HOST_BRIDGE_REQUEST_V1 *)((UINT8 *)(UINTN)Ram + 0x4000);
  Response = (ARM64_HOST_BRIDGE_RESPONSE_V1 *)((UINT8 *)(UINTN)Ram + 0x4080);
  Services->SetMem (Request, sizeof (*Request), 0);
  Request->Signature = ARM64_HOST_BRIDGE_SIGNATURE;
  Request->Version = ARM64_HOST_BRIDGE_VERSION;
  Request->HeaderSize = sizeof (*Request);
  Request->TotalSize = sizeof (*Request);
  Request->Operation = Arm64HostBridgeOperationDiscover;
  Request->RequestId = 1;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitHvc || Cpu.Pc != 0x1004 ||
      EFI_ERROR (Arm64HostBridgeInitialize (&Bridge, (VOID *)(UINTN)Ram, 5 * EFI_PAGE_SIZE)) ||
      EFI_ERROR (Arm64HostBridgeHandleException (&Bridge, Exit.Esr, &Cpu.X[0], Cpu.X[1])) ||
      Cpu.X[0] != EFI_SUCCESS || Response->RequestId != 1 || Response->Status != EFI_SUCCESS)
    goto Finish;
  // Translate a guest virtual address to the VMApple DMA doorbell.
  OcMmioBus Bus;
  UINTN DoorbellCalls = 0;
  OcMmioInit (&Bus);
  if (!OcMmioRegister (&Bus, OC_VMAPPLE_DMA_CONFIG_BASE, 8, CountDoorbell, &DoorbellCalls) ||
      EFI_ERROR (Arm64TcgRuntimeSetMmio (Runtime, &Bus))) goto Finish;
  Tables[0x2000 / 8 + 4] = 0x4ff000 | 3 | (1 << 10);
  UINT32 DeviceProgram[] = {
    0xf9000001, // STR X1, [X0]
    0xf9400002  // LDR X2, [X0]
  };
  Services->CopyMem ((UINT8 *)(UINTN)Ram + 0x3000, DeviceProgram, sizeof (DeviceProgram));
  Cpu.Pc = 0x1000;
  Cpu.X[0] = 0x4ff8;
  Cpu.X[1] = 0x1234;
  Cpu.X[2] = 0xffff;
  for (UINTN Index = 0; Index < 2; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if (DoorbellCalls != 2 || Cpu.X[2] != 0 ||
      EFI_ERROR (Arm64TcgRuntimeSetMmio (Runtime, NULL))) goto Finish;
  // Route the virtual timer through the GIC and acknowledge it from EL1.
  STATIC OcGicV3 Gic; // Keep the interrupt model off the small EFI test stack.
  OcGicInit (&Gic);
  OcMmioBus GicBus;
  OcMmioInit (&GicBus);
  if (!OcMmioRegister (&GicBus, 0x10000000, 0x10000, OcGicDistributor, &Gic) ||
      !OcMmioRegister (&GicBus, 0x10010000, 0x20000, OcGicRedistributor, &Gic) ||
      EFI_ERROR (Arm64TcgRuntimeSetMmio (Runtime, &GicBus)) ||
      EFI_ERROR (Arm64TcgRuntimeSetGic (Runtime, &Gic)) ||
      EFI_ERROR (Arm64TcgRuntimeSetTimer (Runtime, 24000000))) goto Finish;
  Tables[0x2000 / 8 + 5] = 0x10000000 | 3 | (1 << 10);
  Tables[0x2000 / 8 + 6] = 0x10010000 | 3 | (1 << 10);
  Tables[0x2000 / 8 + 7] = 0x10020000 | 3 | (1 << 10);
  UINT32 Store = 0xb9000001; // STR W1, [X0]
  Services->CopyMem ((UINT8 *)(UINTN)Ram + 0x3000, &Store, sizeof (Store));
  UINT64 Addresses[] = { 0x6014, 0x5000, 0x7080, 0x7100 };
  UINT64 Values[] = { 0, 2, 1U << 27, 1U << 27 };
  Cpu.Pstate = 0x85;
  for (UINTN Index = 0; Index < ARRAY_SIZE (Addresses); ++Index) {
    Cpu.Pc = 0x1000;
    Cpu.X[0] = Addresses[Index];
    Cpu.X[1] = Values[Index];
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  int Read;
  UINT64 Reg = 1;
  if (!OcGicCpuRegister (&Gic, 0xd518cce0, &Reg, &Read)) goto Finish;
  UINT32 GicProgram[] = {
    0xd51be321, // MSR CNTV_CTL_EL0, X1
    0xd51be302, // MSR CNTV_TVAL_EL0, X2
    0xd538cc03, // MRS X3, ICC_IAR1_EL1
    0xd518cc23  // MSR ICC_EOIR1_EL1, X3
  };
  Services->CopyMem ((UINT8 *)(UINTN)Ram + 0x3000, GicProgram, sizeof (GicProgram));
  Cpu.Pc = 0x1000;
  Cpu.Pstate = 0x85;
  Cpu.X[1] = 1;
  Cpu.X[2] = 1;
  for (UINTN Index = 0; Index < 2; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if (EFI_ERROR (Arm64TcgRuntimeAdvanceTimer (Runtime, 1))) goto Finish;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Cpu.X[3] != 27) goto Finish;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus)) goto Finish;
  Cpu.Pstate = 5;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitGuestException ||
      Cpu.Pc != 0x1280) goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetTimer (Runtime, 0)) ||
      EFI_ERROR (Arm64TcgRuntimeSetGic (Runtime, NULL)) ||
      EFI_ERROR (Arm64TcgRuntimeSetMmio (Runtime, NULL))) goto Finish;
  // Configure the MMU using guest MSR instructions and fetch through it.
  OcEl1Registers Regs;
  Services->SetMem (&Regs, sizeof (Regs), 0);
  if (EFI_ERROR (Arm64TcgRuntimeSetSystem (Runtime, &Regs))) goto Finish;
  Tables[0x2000 / 8 + 3] = 0x3000 | 3 | (1 << 10);
  UINT32 SystemProgram[] = {
    0xd5182041, // MSR TCR_EL1, X1
    0xd5181002, // MSR SCTLR_EL1, X2
    0xd5381003, // MRS X3, SCTLR_EL1
    0xd5181004  // MSR SCTLR_EL1, X4
  };
  Services->CopyMem ((UINT8 *)(UINTN)Ram + 0x3000, SystemProgram, sizeof (SystemProgram));
  Cpu.Pc = 0x3000;
  Cpu.Pstate = 5;
  Cpu.X[1] = 25 | (16ULL << 16) | (1ULL << 23) | (2ULL << 30) | (5ULL << 32);
  Cpu.X[2] = 1;
  Cpu.X[4] = 0;
  for (UINTN Index = 0; Index < 4; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if (Cpu.X[3] != 1 || Cpu.Pc != 0x3010 ||
      EFI_ERROR (Arm64TcgRuntimeGetSystem (Runtime, &Regs)) || Regs.sctlr != 0)
    goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetSystem (Runtime, NULL))) goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetEl1 (Runtime, NULL)) ||
      EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, NULL, NULL))) goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetEl1 (Runtime, &El1))) goto Finish;
  // Verify VMApple firmware calls through the actual HVC instruction path.
  ((UINT32 *)((UINT8 *)(UINTN)Ram + 0x3000))[0] = 0xd4000002; // HVC #0
  Cpu.Pc = 0x3000;
  Cpu.Pstate = 5;
  Cpu.X[0] = 0xc1000001;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitHvc) goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetVmappleCalls (Runtime, TRUE))) goto Finish;
  Cpu.Pc = 0x3000;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitBlockComplete ||
      Cpu.Pc != 0x3004 || Cpu.X[0] != MAX_UINT64) goto Finish;
  Cpu.Pc = 0x3000;
  Cpu.X[0] = 0xc1000100;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitHvc ||
      Cpu.X[0] != 0xc1000100) goto Finish;
  // A guest follows EFI ConOut pointers and calls OutputString via HVC.
  mConsoleTestStage = 1;
  OcEfiConsole Console;
  UINTN ConsoleCalls = 0;
  UINT8 *RamBytes = (UINT8 *)(UINTN)Ram;
  CONST UINT32 ConsoleProgram[] = {
    0xf9402029, // LDR X9, [X1, #64] (SystemTable->ConOut)
    0xf9400528, // LDR X8, [X9, #8] (OutputString)
    0x91000120, // ADD X0, X9, #0 (This)
    0x91100021, // ADD X1, X1, #1024 (string)
    0xd63f0100, // BLR X8
    0xd503201f  // NOP
  };
  if (!OcEfiConsoleInit (&Console, RamBytes, 5 * EFI_PAGE_SIZE, 0x3100, 0x3200, 0x3300))
    goto Finish;
  Services->CopyMem (RamBytes + 0x3400, (VOID *)ConsoleProgram, sizeof (ConsoleProgram));
  ((UINT16 *)(RamBytes + 0x3500))[0] = 'O';
  ((UINT16 *)(RamBytes + 0x3500))[1] = 'K';
  ((UINT16 *)(RamBytes + 0x3500))[2] = 0;
  Cpu.Pc = 0x3400;
  Cpu.Pstate = 5;
  Cpu.X[1] = Console.system_table;
  for (UINTN Index = 0; Index < 5; ++Index) {
    mConsoleTestStage = 2 + Index;
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  mConsoleTestStage = 7;
  if (Cpu.Pc != Console.trampoline) goto Finish;
  mConsoleTestStage = 8;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitHvc ||
      (Exit.Esr & 0xffff) != OC_EFI_CONSOLE_HVC) goto Finish;
  mConsoleTestStage = 9;
  if (!OcEfiConsoleDispatch (&Console, Cpu.Pc, Exit.Esr, &Cpu.X[0], Cpu.X[1],
                              ConsoleSink, &ConsoleCalls) ||
      Cpu.X[0] != 0 || ConsoleCalls != 1) goto Finish;
  mConsoleTestStage = 10;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Cpu.Pc != 0x3414) goto Finish;
  // Follow the system table to GetMemoryMap and dispatch from an actual HVC.
  STATIC OcEfiMemory GuestMemory;
  OcEfiBoot Boot;
  if (!OcEfiMemoryInit (&GuestMemory, 0x4000, 1) ||
      !OcEfiBootInit (&Boot, &Console, &GuestMemory, 0x3600, 0x3800, 1)) goto Finish;
  CONST UINT32 MapProgram[] = {
    0xf9403028, // LDR X8, [X1, #96] (SystemTable->BootServices)
    0xf9401d08, // LDR X8, [X8, #56] (GetMemoryMap)
    0xd63f0100, // BLR X8
    0xd503201f  // NOP
  };
  Services->CopyMem (RamBytes + 0x3400, (VOID *)MapProgram, sizeof (MapProgram));
  Services->SetMem (RamBytes + 0x3900, 0x40, 0);
  Cpu.Pc = 0x3400;
  Cpu.X[0] = 0x3900;
  Cpu.X[1] = Console.system_table;
  Cpu.X[2] = 0x3910;
  Cpu.X[3] = 0x3920;
  Cpu.X[4] = 0x3930;
  for (UINTN Index = 0; Index < 3; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitHvc ||
      !OcEfiBootDispatch (&Boot, Cpu.Pc, Exit.Esr, Cpu.X) ||
      Cpu.X[0] != OC_EFI_BUFFER_TOO_SMALL ||
      *(UINT64 *)(RamBytes + 0x3900) != OC_EFI_DESCRIPTOR_SIZE) goto Finish;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Cpu.Pc != 0x340c) goto Finish;
  // VMApple-style physical RAM at 4 GiB, including page-table walks.
  if (EFI_ERROR (Arm64TcgRuntimeDestroy (&Runtime))) goto Finish;
  Memory.GuestRamBase = 0x100000000ULL;
  if (EFI_ERROR (Arm64TcgRuntimeCreate (&Memory, &Runtime))) goto Finish;
  Services->SetMem (Tables, 3 * EFI_PAGE_SIZE, 0);
  Tables[0] = Memory.GuestRamBase + 0x1000 + 3;
  Tables[0x1000 / 8] = Memory.GuestRamBase + 0x2000 + 3;
  Tables[0x2000 / 8 + 1] = Memory.GuestRamBase + 0x3000 + 3 + (1 << 10);
  CONST UINT32 BaseProgram[] = { 0xf9000002, 0xf9400001 }; // STR X2, [X0]; LDR X1, [X0]
  Services->CopyMem (RamBytes + 0x3000, (VOID *)BaseProgram, sizeof (BaseProgram));
  Cpu.Pc = Memory.GuestRamBase + 0x3000;
  Cpu.X[0] = Memory.GuestRamBase + 0x4000;
  Cpu.X[2] = 0x12345678;
  for (UINTN Index = 0; Index < 2; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if (Cpu.X[1] != 0x12345678 ||
      !EFI_ERROR (Arm64TcgResolveSpan (&Memory, Memory.GuestRamBase - 1, 1, &Resolved)) ||
      !EFI_ERROR (Arm64TcgResolveSpan (&Memory, Memory.GuestRamBase + Memory.GuestRamSize, 1, &Resolved)))
    goto Finish;
  Translation.root = Memory.GuestRamBase;
  if (EFI_ERROR (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1000, 4,
                    OcS1Execute, &Resolved, &Result)) || Resolved != RamBytes + 0x3000 ||
      EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, &Translation, NULL))) goto Finish;
  Cpu.Pc = 0x1000;
  Cpu.X[0] = 0x1004; // Store through the same virtual page.
  Cpu.X[2] = 0xd503201f;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1 ||
      *(UINT32 *)(RamBytes + 0x3004) != 0xd503201f) goto Finish;
  mConsoleTestStage = 11;
  // EFI service pointers also use the nonzero physical window.
  if (EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, NULL, NULL))) goto Finish;
  UINT64 Base = Memory.GuestRamBase;
  if (EFI_ERROR (Arm64TcgRuntimeSetEl1 (Runtime, &El1))) goto Finish;
  if (!OcEfiConsoleInitAt (&Console, RamBytes, 5 * EFI_PAGE_SIZE, Base,
                           Base+0x3100, Base+0x3200, Base+0x3300) ||
      !OcEfiMemoryInit (&GuestMemory, Base+0x4000, 1) ||
      !OcEfiBootInit (&Boot, &Console, &GuestMemory, Base+0x3600, Base+0x3800, Base+1))
    goto Finish;
  mConsoleTestStage = 12;
  Services->CopyMem (RamBytes + 0x3400, (VOID *)MapProgram, sizeof (MapProgram));
  Services->SetMem (RamBytes + 0x3900, 0x40, 0);
  Cpu.Pc = Base+0x3400;
  Cpu.X[0] = Base+0x3900;
  Cpu.X[1] = Console.system_table;
  Cpu.X[2] = Base+0x3910;
  Cpu.X[3] = Base+0x3920;
  Cpu.X[4] = Base+0x3930;
  for (UINTN Index = 0; Index < 3; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  mConsoleTestStage = 13;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitHvc) goto Finish;
  mConsoleTestStage = 14;
  if (!OcEfiBootDispatch (&Boot, Cpu.Pc, Exit.Esr, Cpu.X) ||
      Cpu.X[0] != OC_EFI_BUFFER_TOO_SMALL ||
      *(UINT64 *)(RamBytes + 0x3900) != OC_EFI_DESCRIPTOR_SIZE) goto Finish;
  // Separate low firmware RAM and high DRAM, as required by VMApple.
  if (EFI_ERROR (Arm64TcgRuntimeDestroy (&Runtime)) ||
      EFI_ERROR (Services->AllocatePages (AllocateAnyPages, EfiLoaderData, 4, &Aux)))
    goto Finish;
  Services->SetMem ((VOID *)(UINTN)Aux, 4 * EFI_PAGE_SIZE, 0);
  Memory.AuxRam = (VOID *)(UINTN)Aux;
  Memory.AuxRamBase = 0x100000;
  Memory.AuxRamSize = 4 * EFI_PAGE_SIZE;
  if (EFI_ERROR (Arm64TcgRuntimeCreate (&Memory, &Runtime))) goto Finish;
  UINT64 *AuxTables = (UINT64 *)(UINTN)Aux;
  AuxTables[0] = 0x101003;
  AuxTables[0x1000/8] = 0x102003;
  AuxTables[0x2000/8+1] = Memory.GuestRamBase + 0x3000 + 3 + (1 << 10);
  Services->CopyMem ((UINT8 *)(UINTN)Aux + 0x3000, (VOID *)BaseProgram, sizeof (BaseProgram));
  Cpu.Pc = 0x103000;
  Cpu.X[0] = Memory.GuestRamBase + 0x4000;
  Cpu.X[2] = 0x87654321;
  for (UINTN Index = 0; Index < 2; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if (Cpu.X[1] != 0x87654321 ||
      !EFI_ERROR (Arm64TcgResolveSpan (&Memory, 0x103fff, 2, &Resolved))) goto Finish;
  Translation.root = 0x100000;
  if (EFI_ERROR (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1000, 4,
                    OcS1Execute, &Resolved, &Result)) || Resolved != RamBytes + 0x3000 ||
      EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, &Translation, NULL))) goto Finish;
#ifdef OC_ARM64_QEMU_TCG
  // Verify paired transfers, writeback, register arithmetic and DAIF through TCG.
  if (EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, NULL, NULL)) ||
      EFI_ERROR (Arm64TcgRuntimeSetEl1 (Runtime, &El1))) goto Finish;
  CONST UINT32 PairProgram[] = {
    0xa8810801, // STP X1, X2, [X0], #16
    0xa9ff1003, // LDP X3, X4, [X0, #-16]!
    0x29010801, // STP W1, W2, [X0, #8]
    0x29411805, // LDP W5, W6, [X0, #8]
    0xeb0804ff, // SUBS XZR, X7, X8, LSL #1
    0xab880ce9, // ADDS X9, X7, X8, ASR #3
    0xd50342df, // MSR DAIFSet, #2
    0xd50342ff  // MSR DAIFClr, #2
  };
  Services->CopyMem ((UINT8 *)(UINTN)Aux + 0x3000, (VOID *)PairProgram, sizeof (PairProgram));
  Cpu.Pc = 0x103000;
  Cpu.Pstate = 5;
  Cpu.X[0] = Memory.GuestRamBase + 0x4000;
  Cpu.X[1] = 0x1122334455667788ULL;
  Cpu.X[2] = 0x8877665544332211ULL;
  Cpu.X[7] = 0x8000000000000000ULL;
  Cpu.X[8] = 0x4000000000000000ULL;
  for (UINTN Index = 0; Index < 8; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
    if (Index == 1 && (Cpu.X[0] != Memory.GuestRamBase + 0x4000 ||
                       Cpu.X[3] != Cpu.X[1] || Cpu.X[4] != Cpu.X[2])) goto Finish;
    if (Index == 3 && (Cpu.X[5] != 0x55667788 || Cpu.X[6] != 0x44332211)) goto Finish;
    if (Index == 4 && (Cpu.Pstate & 0xf0000000) != 0x60000000) goto Finish;
    if (Index == 5 && (Cpu.X[9] != 0x8800000000000000ULL ||
                       (Cpu.Pstate & 0xf0000000) != 0x80000000)) goto Finish;
    if (Index == 6 && !(Cpu.Pstate & 0x80)) goto Finish;
    if (Index == 7 && (Cpu.Pstate & 0x80)) goto Finish;
  }
  Cpu.Pc = 0x103000;
  Cpu.X[0] = Memory.GuestRamBase + Memory.GuestRamSize - 8;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitMemoryFault ||
      Cpu.Pc != 0x103000) goto Finish;
#endif
  Status = EFI_SUCCESS;
Finish:
  if (Runtime != NULL) {
    RunStatus = Arm64TcgRuntimeDestroy (&Runtime);
    if (EFI_ERROR (RunStatus)) Status = RunStatus;
  }
  if (Aux != 0) {
    EFI_STATUS AuxStatus = Services->FreePages (Aux, 4);
    if (EFI_ERROR (AuxStatus)) Status = AuxStatus;
  }
  {
    EFI_STATUS FreeStatus = Services->FreePages (Ram, 5);
    return EFI_ERROR (Status) ? Status : FreeStatus;
  }
}
