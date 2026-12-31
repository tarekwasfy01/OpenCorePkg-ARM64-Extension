/** @file
  Boot-services prototype using QEMU's scalar x64 emission primitives.

  This is a limited straight-line adapter. It does not implement QEMU's TCG
  IR, system CPU, MMU or exception machinery and is not a macOS boot provider.

  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include "Arm64TcgRuntime.h"
#include "GuestMemory.h"
#include "../Platform/Vmapple/Smccc.h"
#include "GuestVirtualMemory.h"
#include "X64JitCodePages.h"
#include "Qemu/Decode/A64Decode.h"
#include "Qemu/Emitter/ScalarEmitter.h"
#ifdef OC_ARM64_QEMU_TCG
#include "Qemu/Port/RuntimeTcg.h"
#include "Qemu/Port/Runtime/ProbeDecode.h"
#define OC_TCG_CACHE_ENTRIES 64
typedef struct {
  UINT32 Words[OC_QEMU_STRAIGHT_MAX_INSTRUCTIONS];
  UINTN Count;
} OC_TCG_CACHE_ENTRY;
STATIC ARM64_TCG_RUNTIME *mQemuOwner;
#endif

struct ARM64_TCG_RUNTIME {
  ARM64_TCG_RUNTIME_CONFIG  Config;
  ARM64_X64_JIT_CODE_PAGES  Code;
  OcS1Config                 Lower;
  OcS1Config                 Upper;
  BOOLEAN                    HasLower;
  BOOLEAN                    HasUpper;
  BOOLEAN                    HasEl1;
  BOOLEAN                    IrqAsserted;
  BOOLEAN                    HasSystem;
  BOOLEAN                    TranslationEnabled;
  OcEl1Registers             System;
  CONST OcMmioBus            *Mmio;
  OcGicV3                    *Gic;
  BOOLEAN                    VmappleCalls;
  BOOLEAN                    HasTimer;
  OcGenericTimer             Timer;
  OcEl1State                 El1;
  ARM64_TCG_STATS            Stats;
#ifdef OC_ARM64_QEMU_TCG
  OC_TCG_CACHE_ENTRY         Cache[OC_TCG_CACHE_ENTRIES];
  UINTN                      CacheCount;
#endif
};

EFI_STATUS
EFIAPI
Arm64TcgRuntimeCreate (
  IN CONST ARM64_TCG_RUNTIME_CONFIG  *Config,
  OUT ARM64_TCG_RUNTIME               **Runtime
  )
{
  ARM64_TCG_RUNTIME  *NewRuntime;
  EFI_STATUS         Status;

  if (Runtime == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *Runtime = NULL;
#ifdef OC_ARM64_QEMU_TCG
  if (mQemuOwner != NULL) return EFI_ALREADY_STARTED;
  if ((Config != NULL) && (Config->CodeCachePageCount < 2)) return EFI_INVALID_PARAMETER;
#endif
  Status = Arm64TcgValidateConfig (Config);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (gBS == NULL) {
    return EFI_UNSUPPORTED;
  }

  Status = gBS->AllocatePool (EfiLoaderData, sizeof (*NewRuntime), (VOID **)&NewRuntime);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->SetMem (NewRuntime, sizeof (*NewRuntime), 0);
  NewRuntime->Config = *Config;
  Status = Arm64X64JitCodePagesAllocate (gBS, &NewRuntime->Code, Config->CodeCachePageCount);
  if (EFI_ERROR (Status)) {
    if (NewRuntime->Code.PageCount != 0) {
      Arm64X64JitCodePagesFree (gBS, &NewRuntime->Code);
    }

    gBS->FreePool (NewRuntime);
    return Status;
  }

#ifdef OC_ARM64_QEMU_TCG
  mQemuOwner = NewRuntime;
#endif
  *Runtime = NewRuntime;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetTranslation (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN CONST OcS1Config     *Lower OPTIONAL,
  IN CONST OcS1Config     *Upper OPTIONAL
  )
{
  if ((Runtime == NULL) ||
      ((Lower != NULL) && (!OcS1ValidConfig (Lower) || (Lower->upper != 0))) ||
      ((Upper != NULL) && (!OcS1ValidConfig (Upper) || (Upper->upper != 1)))) {
    return EFI_INVALID_PARAMETER;
  }
  Runtime->TranslationEnabled = (Lower != NULL) || (Upper != NULL);
  Runtime->HasLower = Lower != NULL;
  Runtime->HasUpper = Upper != NULL;
  if (Lower != NULL) Runtime->Lower = *Lower;
  if (Upper != NULL) Runtime->Upper = *Upper;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetEl1 (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN CONST OcEl1State     *State OPTIONAL
  )
{
  if ((Runtime == NULL) || ((State != NULL) && ((State->vbar & 0x7ff) != 0))) {
    return EFI_INVALID_PARAMETER;
  }
  Runtime->HasEl1 = State != NULL;
  if (State != NULL) Runtime->El1 = *State;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeGetEl1 (
  IN CONST ARM64_TCG_RUNTIME *Runtime,
  OUT OcEl1State             *State
  )
  {
  if ((Runtime == NULL) || (State == NULL)) return EFI_INVALID_PARAMETER;
  if (!Runtime->HasEl1) return EFI_NOT_READY;
  *State = Runtime->El1;
  return EFI_SUCCESS;
  }

/* Derive both TTBR regions before changing the live translation state. */
STATIC EFI_STATUS
ApplySystem (IN OUT ARM64_TCG_RUNTIME *Runtime, IN CONST OcEl1Registers *Regs)
{
  OcS1Config Lower, Upper;
  BOOLEAN HasLower = FALSE, HasUpper = FALSE;
  if (Regs->sctlr & 1) {
    if (!(Regs->tcr & (1ULL << 7))) {
      if (OcS1ConfigFromRegisters (Regs->tcr, Regs->ttbr0, Regs->sctlr, 0, 0, &Lower) != OcS1Ok)
        return EFI_UNSUPPORTED;
      HasLower = TRUE;
    }
    if (!(Regs->tcr & (1ULL << 23))) {
      if (OcS1ConfigFromRegisters (Regs->tcr, Regs->ttbr1, Regs->sctlr, 1, 0, &Upper) != OcS1Ok)
        return EFI_UNSUPPORTED;
      HasUpper = TRUE;
    }
  }
  Runtime->System = *Regs;
  Runtime->TranslationEnabled = !!(Regs->sctlr & 1);
  Runtime->HasLower = HasLower;
  Runtime->HasUpper = HasUpper;
  if (HasLower) Runtime->Lower = Lower;
  if (HasUpper) Runtime->Upper = Upper;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetSystem (IN OUT ARM64_TCG_RUNTIME *Runtime,
                        IN CONST OcEl1Registers *Registers OPTIONAL)
{
  EFI_STATUS Status;
  if (Runtime == NULL) return EFI_INVALID_PARAMETER;
  if (Registers == NULL) {
    Runtime->HasSystem = FALSE;
    Runtime->TranslationEnabled = FALSE;
    Runtime->HasLower = Runtime->HasUpper = FALSE;
    return EFI_SUCCESS;
  }
  if (!Runtime->HasEl1) return EFI_NOT_READY;
  Status = ApplySystem (Runtime, Registers);
  if (!EFI_ERROR (Status)) Runtime->HasSystem = TRUE;
  return Status;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeGetSystem (IN CONST ARM64_TCG_RUNTIME *Runtime, OUT OcEl1Registers *Registers)
{
  if ((Runtime == NULL) || (Registers == NULL)) return EFI_INVALID_PARAMETER;
  if (!Runtime->HasSystem) return EFI_NOT_READY;
  *Registers = Runtime->System;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetGic (IN OUT ARM64_TCG_RUNTIME *Runtime, IN OUT OcGicV3 *Gic OPTIONAL)
{
  if (Runtime == NULL) return EFI_INVALID_PARAMETER;
  Runtime->Gic = Gic;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetMmio (IN OUT ARM64_TCG_RUNTIME *Runtime, IN CONST OcMmioBus *Bus OPTIONAL)
{
  if (Runtime == NULL || (Bus != NULL && Bus->count > OC_MMIO_MAX_REGIONS))
    return EFI_INVALID_PARAMETER;
  Runtime->Mmio = Bus;
  return EFI_SUCCESS;
}

/* Return the physical address for a data access without requiring RAM backing. */
STATIC EFI_STATUS
TranslateDeviceAddress (IN ARM64_TCG_RUNTIME *Runtime, IN UINT64 Address,
                        IN OcS1Access Access, OUT UINT64 *Physical)
{
  OcS1Result Result;
  CONST OcS1Config *Config;
  if (!Runtime->TranslationEnabled) {
    *Physical = Address;
    return EFI_SUCCESS;
  }
  if (Address >> 63) {
    if (!Runtime->HasUpper) return EFI_NO_MAPPING;
    Config = &Runtime->Upper;
  } else {
    if (!Runtime->HasLower) return EFI_NO_MAPPING;
    Config = &Runtime->Lower;
  }
  EFI_STATUS Status = Arm64TcgTranslateAddress (&Runtime->Config, Config, Address, Access, &Result);
  if (!EFI_ERROR (Status)) *Physical = Result.physical;
  return Status;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetVmappleCalls (IN OUT ARM64_TCG_RUNTIME *Runtime, IN BOOLEAN Enabled)
{
  if (Runtime == NULL) return EFI_INVALID_PARAMETER;
  Runtime->VmappleCalls = !!Enabled;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetTimer (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN UINT32                 Frequency
  )
{
  if (Runtime == NULL) return EFI_INVALID_PARAMETER;
  Runtime->HasTimer = Frequency != 0;
  if (Frequency != 0) OcTimerInit (&Runtime->Timer, Frequency);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeAdvanceTimer (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN UINT64                 Ticks
  )
{
  if (Runtime == NULL) return EFI_INVALID_PARAMETER;
  if (!Runtime->HasTimer) return EFI_NOT_READY;
  OcTimerAdvance (&Runtime->Timer, Ticks);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeSetIrq (
  IN OUT ARM64_TCG_RUNTIME *Runtime,
  IN BOOLEAN               Asserted
  )
{
  if (Runtime == NULL) return EFI_INVALID_PARAMETER;
  if (!Runtime->HasEl1) return EFI_NOT_READY;
  Runtime->IrqAsserted = Asserted;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeGetStats (
  IN CONST ARM64_TCG_RUNTIME *Runtime,
  OUT ARM64_TCG_STATS        *Stats
  )
{
  if ((Runtime == NULL) || (Stats == NULL)) return EFI_INVALID_PARAMETER;
  *Stats = Runtime->Stats;
  return EFI_SUCCESS;
}

/* Resolve a fetch or data access using the selected translation regime. */
STATIC EFI_STATUS
ResolveAccess (
  IN  ARM64_TCG_RUNTIME *Runtime,
  IN  UINT64             Address,
  IN  UINTN              Length,
  IN  OcS1Access         Access,
  OUT VOID             **Span
  )
{
  CONST OcS1Config *Translation;
  OcS1Result Result;
  if (!Runtime->TranslationEnabled) {
    return Arm64TcgResolveSpan (&Runtime->Config, Address, Length, Span);
  }
  if ((Address >> 63) != 0) {
    if (!Runtime->HasUpper) return EFI_NO_MAPPING;
    Translation = &Runtime->Upper;
  } else {
    if (!Runtime->HasLower) return EFI_NO_MAPPING;
    Translation = &Runtime->Lower;
  }
  return Arm64TcgResolveVirtualSpan (&Runtime->Config, Translation, Address, Length,
                                     Access, Span, &Result);
}

typedef VOID (EFIAPI *ARM64_STRAIGHT_FUNCTION)(ARM64_TCG_CPU_STATE *Cpu);
typedef VOID (EFIAPI *ARM64_MEMORY_FUNCTION)(ARM64_TCG_CPU_STATE *Cpu, VOID *Span);

EFI_STATUS
EFIAPI
Arm64TcgRuntimeRunBlock (
  IN OUT ARM64_TCG_RUNTIME    *Runtime,
  IN OUT ARM64_TCG_CPU_STATE  *Cpu,
  IN UINT32                   MaxInstructions,
  OUT ARM64_TCG_EXIT          *Exit
  )
{
  UINT32          Instructions[OC_QEMU_STRAIGHT_MAX_INSTRUCTIONS];
  OC_A64_DECODED  Decoded;
  UINTN           Count;
  UINTN           Limit;
#ifndef OC_ARM64_QEMU_TCG
  UINTN           Written;
#else
  OcProbeState    TcgState;
  OcProbeInstruction Probe;
  UINTN           BlockIndex;
#endif
  UINT64          Address;
  UINT64          DataAddress;
  UINT8           *Bytes;
  VOID            *DataSpan;
  BOOLEAN         MemoryBlock;
  EFI_STATUS      Status;

  if ((Runtime == NULL) || (Cpu == NULL) || (Exit == NULL) || (MaxInstructions == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  gBS->SetMem (Exit, sizeof (*Exit), 0);
  Exit->Pc = Cpu->Pc;
  if ((Cpu->Pc & 3) != 0) {
    Exit->Reason = Arm64TcgExitMemoryFault;
    Exit->Far = Cpu->Pc;
    return EFI_SUCCESS;
  }

  if (Runtime->Gic != NULL) {
    OcGicSetLine (Runtime->Gic, OC_GIC_VIRTUAL_TIMER,
                  Runtime->HasTimer && OcTimerIrq (&Runtime->Timer));
  }
  BOOLEAN TimerIrq = Runtime->Gic == NULL && Runtime->HasTimer && OcTimerIrq (&Runtime->Timer);
  if (Runtime->HasEl1 && (Runtime->IrqAsserted || TimerIrq ||
                          (Runtime->Gic != NULL && OcGicIrq (Runtime->Gic)))) {
    OcEl1Frame Frame = { Cpu->Sp, Cpu->Pc, Cpu->Pstate };
    if (OcEl1Irq (&Runtime->El1, &Frame)) {
      Cpu->Sp = Frame.sp;
      Cpu->Pc = Frame.pc;
      Cpu->Pstate = Frame.pstate;
      Exit->Reason = Arm64TcgExitGuestException;
      Exit->Pc = Cpu->Pc;
      return EFI_SUCCESS;
    }
  }

  Limit = MaxInstructions < OC_QEMU_STRAIGHT_MAX_INSTRUCTIONS
          ? MaxInstructions : OC_QEMU_STRAIGHT_MAX_INSTRUCTIONS;
  Count = 0;
  Address = Cpu->Pc;
  DataSpan = NULL;
  MemoryBlock = FALSE;
  while (Count < Limit) {
    Status = ResolveAccess (Runtime, Address, 4, OcS1Execute, (VOID **)&Bytes);
    if (EFI_ERROR (Status)) {
      if (Count == 0) {
        Exit->Reason = Arm64TcgExitMemoryFault;
        Exit->Far = Address;
        return EFI_SUCCESS;
      }

      break;
    }

    Instructions[Count] = (UINT32)Bytes[0] | ((UINT32)Bytes[1] << 8) |
                          ((UINT32)Bytes[2] << 16) | ((UINT32)Bytes[3] << 24);
    if (Runtime->Gic != NULL &&
        (((Cpu->Pstate & 15) == 4) || ((Cpu->Pstate & 15) == 5))) {
      UINT32 Rt = Instructions[Count] & 31;
      UINT64 Value = Rt == 31 ? 0 : Cpu->X[Rt];
      int Read = 0;
      // Do not probe a side-effecting register until prior instructions finish.
      UINT32 Key = Instructions[Count] & 0xffffffe0U;
      BOOLEAN GicOp = (Key == 0xd538cc00U) || (Key == 0xd518cc20U) ||
                      (Key == 0xd5384600U) || (Key == 0xd5184600U) ||
                      (Key == 0xd538cce0U) || (Key == 0xd518cce0U) ||
                      (Key == 0xd538cca0U) || (Key == 0xd518cca0U) ||
                      (Key == 0xd538cc80U) || (Key == 0xd538cb60U) ||
                      (Key == 0xd518cba0U);
      if (GicOp) {
        if (Count != 0) break;
        if (!OcGicCpuRegister (Runtime->Gic, Instructions[0], &Value, &Read)) {
          Exit->Reason = Arm64TcgExitUnsupportedInstruction;
          return EFI_SUCCESS;
        }
        if (Read && Rt != 31) Cpu->X[Rt] = Value;
        Cpu->Pc += 4;
        Exit->InstructionCount = 1;
        Exit->Pc = Cpu->Pc;
        Exit->Reason = Arm64TcgExitBlockComplete;
        return EFI_SUCCESS;
      }
    }
    // WFI yields control to the machine scheduler. Resume after an interrupt
    // becomes pending. WFE may also wake spuriously on this single CPU model.
    if (Instructions[Count] == 0xd503207fU || Instructions[Count] == 0xd503205fU) {
      if (Count != 0) break;
      Cpu->Pc += 4;
      Exit->InstructionCount = 1;
      Exit->Pc = Cpu->Pc;
      Exit->Reason = Arm64TcgExitHalted;
      return EFI_SUCCESS;
    }
    // With no cached guest TLB or instruction cache, the supported barriers
    // and TLBI have no additional state to invalidate in this single CPU.
    if (Runtime->HasEl1 && (((Cpu->Pstate & 15) == 4) || ((Cpu->Pstate & 15) == 5))) {
      UINT32 Insn = Instructions[Count];
      UINT32 Masked = Insn & 0xfffff0ffU;
      BOOLEAN Set = Masked == 0xd50340dfU;
      BOOLEAN Clear = Masked == 0xd50340ffU;
      BOOLEAN Barrier = (Masked == 0xd503309fU) || (Masked == 0xd50330bfU) ||
                        (Insn == 0xd5033fdfU) || (Insn == 0xd508871fU);
      if (Set || Clear || Barrier) {
        if (Count != 0) break;
        if (Set) Cpu->Pstate |= (UINT64)((Insn >> 8) & 15) << 6;
        if (Clear) Cpu->Pstate &= ~((UINT64)((Insn >> 8) & 15) << 6);
        Cpu->Pc += 4;
        Exit->InstructionCount = 1;
        Exit->Pc = Cpu->Pc;
        Exit->Reason = Arm64TcgExitBlockComplete;
        return EFI_SUCCESS;
      }
    }
    // MRS/MSR are serialized at block boundaries. Commit register writes
    // only after the resulting translation configuration has been validated.
    if (Runtime->HasSystem && Runtime->HasEl1 &&
        (((Cpu->Pstate & 15) == 4) || ((Cpu->Pstate & 15) == 5))) {
      UINT32 Rt = Instructions[Count] & 31;
      UINT64 Value = Rt == 31 ? 0 : Cpu->X[Rt];
      OcEl1Registers Regs = Runtime->System;
      OcEl1State El1 = Runtime->El1;
      int Read = 0;
      if (OcEl1RegisterAccess (&Regs, &El1, Instructions[Count], &Value, &Read)) {
        if (Count != 0) break;
        if (!Read && (El1.vbar & 0x7ff)) {
          Exit->Reason = Arm64TcgExitUnsupportedInstruction;
          return EFI_SUCCESS;
        }
        if (!Read) {
          Status = ApplySystem (Runtime, &Regs);
          if (EFI_ERROR (Status)) {
            Exit->Reason = Arm64TcgExitUnsupportedInstruction;
            return EFI_SUCCESS;
          }
          Runtime->El1 = El1;
        } else if (Rt != 31) {
          Cpu->X[Rt] = Value;
        }
        Cpu->Pc += 4;
        Exit->InstructionCount = 1;
        Exit->Pc = Cpu->Pc;
        Exit->Reason = Arm64TcgExitBlockComplete;
        return EFI_SUCCESS;
      }
    }
    // The timer is exposed only to privileged AArch64 code in this model.
    if (Runtime->HasTimer && (((Cpu->Pstate & 15) == 4) || ((Cpu->Pstate & 15) == 5))) {
      UINT32 Op = Instructions[Count] & 0xffffffe0U;
      BOOLEAN TimerOp = (Op == 0xd53be000U) || (Op == 0xd53be040U) ||
                        (Op == 0xd53be300U) || (Op == 0xd53be320U) ||
                        (Op == 0xd53be340U) || (Op == 0xd51be300U) ||
                        (Op == 0xd51be320U) || (Op == 0xd51be340U);
      if (TimerOp) {
        if (Count != 0) break;
        UINT32 Rt = Instructions[0] & 31;
        UINT64 Value = Rt == 31 ? 0 : Cpu->X[Rt];
        OcTimerSystemRegister (&Runtime->Timer, Instructions[0], &Value);
        if ((Op & 0xff000000U) == 0xd5000000U && (Op & 0x00200000U) && Rt != 31) {
          Cpu->X[Rt] = Value;
        }
        Cpu->Pc += 4;
        Exit->InstructionCount = 1;
        Exit->Pc = Cpu->Pc;
        Exit->Reason = Arm64TcgExitBlockComplete;
        return EFI_SUCCESS;
      }
    }
    // Exception instructions terminate the current block. They are handled
    // only after prior instructions have committed their state.
    // HVC is intercepted by the host. No guest EL2 is provided.
    if (Runtime->HasEl1 && ((Instructions[Count] & 0xffe0001fU) == 0xd4000002U)) {
      if (Count != 0) break;
      if (((Cpu->Pstate & 15) != 4) && ((Cpu->Pstate & 15) != 5)) {
        Exit->Reason = Arm64TcgExitUnsupportedInstruction;
        return EFI_SUCCESS;
      }
      UINT16 Immediate = (UINT16)((Instructions[0] >> 5) & 0xffff);
      if (Runtime->VmappleCalls && OcVmappleSmccc (Immediate, &Cpu->X[0])) {
        Cpu->Pc += 4;
        Exit->Reason = Arm64TcgExitBlockComplete;
        Exit->InstructionCount = 1;
        Exit->Pc = Cpu->Pc;
        return EFI_SUCCESS;
      }
      Runtime->El1.esr = (0x16ULL << 26) | (1ULL << 25) | ((Instructions[0] >> 5) & 0xffff);
      Cpu->Pc += 4;
      Exit->Reason = Arm64TcgExitHvc;
      Exit->InstructionCount = 1;
      Exit->Pc = Cpu->Pc;
      Exit->Esr = Runtime->El1.esr;
      return EFI_SUCCESS;
    }
    if (Runtime->HasEl1 &&
        (((Instructions[Count] & 0xffe0001fU) == 0xd4000001U) ||
         (Instructions[Count] == 0xd69f03e0U))) {
      if (Count != 0) break;
      OcEl1Frame Frame = { Cpu->Sp, Cpu->Pc, Cpu->Pstate };
      if (!OcEl1Step (&Runtime->El1, &Frame, Instructions[0])) {
        Exit->Reason = Arm64TcgExitUnsupportedInstruction;
        return EFI_SUCCESS;
      }
      Cpu->Sp = Frame.sp;
      Cpu->Pc = Frame.pc;
      Cpu->Pstate = Frame.pstate;
      Exit->InstructionCount = 1;
      Exit->Pc = Cpu->Pc;
      Exit->Esr = Runtime->El1.esr;
      Exit->Reason = Instructions[0] == 0xd69f03e0U
                     ? Arm64TcgExitBlockComplete : Arm64TcgExitGuestException;
      return EFI_SUCCESS;
    }
    Status = OcA64Decode (Instructions[Count], &Decoded);
#ifdef OC_ARM64_QEMU_TCG
    if (!EFI_ERROR (Status) && (Decoded.Kind == OcA64Ldp || Decoded.Kind == OcA64Stp)) {
      if (Count != 0) break;
      if (OcProbeDecode (Instructions[0], &Probe) != 0) {
        Exit->Reason = Arm64TcgExitUnsupportedInstruction;
        return EFI_SUCCESS;
      }
      DataAddress = (Decoded.Rn == 31 ? Cpu->Sp : Cpu->X[Decoded.Rn]) +
                    (UINT64)(INT64)(Decoded.PostIndex ? 0 : Decoded.Immediate);
      // Pair accesses currently require ordinary RAM and a single mapping.
      UINTN Size = (UINTN)2 << Decoded.Width;
      if (Runtime->Mmio != NULL) {
        UINT64 Physical;
        if (EFI_ERROR (TranslateDeviceAddress (Runtime, DataAddress,
                       Decoded.Kind == OcA64Ldp ? OcS1Read : OcS1Write, &Physical))) {
          Exit->Reason = Arm64TcgExitMemoryFault;
          Exit->Far = DataAddress;
          return EFI_SUCCESS;
        }
        for (UINTN Index = 0; Index < Runtime->Mmio->count; ++Index) {
          CONST OcMmioRegion *Region = &Runtime->Mmio->regions[Index];
          if (Physical < Region->base + Region->size &&
              (Physical >= Region->base || Size > Region->base - Physical)) {
            Exit->Reason = Arm64TcgExitMemoryFault;
            Exit->Far = DataAddress;
            return EFI_SUCCESS;
          }
        }
      }
      Status = ResolveAccess (Runtime, DataAddress, Size,
                              Decoded.Kind == OcA64Ldp ? OcS1Read : OcS1Write, &DataSpan);
      if (EFI_ERROR (Status)) {
        Exit->Reason = Arm64TcgExitMemoryFault;
        Exit->Far = DataAddress;
        return EFI_SUCCESS;
      }
      MemoryBlock = TRUE;
      Count = 1;
      break;
    }
#endif
    if (!EFI_ERROR (Status) &&
        ((Decoded.Kind == OcA64Ldr) || (Decoded.Kind == OcA64Str)) &&
        (Decoded.Width >= 0) && (Decoded.Width <= 3) &&
        ((Decoded.Sign == 0) || ((Decoded.Kind == OcA64Ldr) && (Decoded.Width < 3))) &&
        ((Decoded.Writeback == 0)
#ifdef OC_ARM64_QEMU_TCG
          || (Decoded.Rn == 31 || Decoded.Rn != Decoded.Rd)
#endif
        ) && (Decoded.Unprivileged == 0)) {
      // Resolve memory only after preceding instructions have updated registers.
      if (Count != 0) {
        break;
      }
#ifdef OC_ARM64_QEMU_TCG
      if (OcProbeDecode (Instructions[0], &Probe) != 0) {
        Exit->Reason = Arm64TcgExitUnsupportedInstruction;
        return EFI_SUCCESS;
      }
#endif
      DataAddress = (Decoded.Rn == 31 ? Cpu->Sp : Cpu->X[Decoded.Rn]) +
                    (UINT64)(INT64)(Decoded.PostIndex ? 0 : Decoded.Immediate);
      if (Decoded.RegOffset) {
        UINT64 Offset = Decoded.Rm == 31 ? 0 : Cpu->X[Decoded.Rm];
        if (Decoded.OffsetOption == 2) Offset = (UINT32)Offset;
        if (Decoded.OffsetOption == 6) Offset = (UINT64)(INT64)(INT32)Offset;
        DataAddress += Offset << Decoded.OffsetShift;
      }
      if (Runtime->Mmio != NULL) {
        UINT64 Physical, Value = 0;
        UINTN Size = (UINTN)1 << Decoded.Width;
        Status = TranslateDeviceAddress (Runtime, DataAddress,
                   Decoded.Kind == OcA64Ldr ? OcS1Read : OcS1Write, &Physical);
        if (EFI_ERROR (Status)) {
          Exit->Reason = Arm64TcgExitMemoryFault;
          Exit->Far = DataAddress;
          return EFI_SUCCESS;
        }
        if (Decoded.Kind == OcA64Str && Decoded.Rd != 31) {
          Value = Cpu->X[Decoded.Rd];
          if (Size < 8) Value &= (1ULL << (Size * 8)) - 1;
        }
        OcMmioStatus Device = OcMmioTransfer (Runtime->Mmio, Physical, (unsigned)Size,
                                              Decoded.Kind == OcA64Str, &Value);
        if (Device == OcMmioFault) {
          Exit->Reason = Arm64TcgExitMemoryFault;
          Exit->Far = DataAddress;
          return EFI_SUCCESS;
        }
        if (Device == OcMmioOk) {
          if (Decoded.Kind == OcA64Ldr && Decoded.Rd != 31) {
            if (Size < 8) Value &= (1ULL << (Size * 8)) - 1;
            if (Decoded.Sign && Size < 8 && (Value & (1ULL << (Size * 8 - 1))))
              Value |= ~((1ULL << (Size * 8)) - 1);
            if (Decoded.Extend) Value = (UINT32)Value;
            Cpu->X[Decoded.Rd] = Value;
          }
          if (Decoded.Writeback) {
            if (Decoded.Rn == 31) Cpu->Sp += (UINT64)(INT64)Decoded.Immediate;
            else Cpu->X[Decoded.Rn] += (UINT64)(INT64)Decoded.Immediate;
          }
          Cpu->Pc += 4;
          Exit->Pc = Cpu->Pc;
          Exit->InstructionCount = 1;
          Exit->Reason = Arm64TcgExitBlockComplete;
          return EFI_SUCCESS;
        }
      }
      Status = ResolveAccess (Runtime, DataAddress, (UINTN)1 << Decoded.Width,
                              Decoded.Kind == OcA64Ldr ? OcS1Read : OcS1Write, &DataSpan);
      if (EFI_ERROR (Status)) {
        Exit->Reason = Arm64TcgExitMemoryFault;
        Exit->Far = DataAddress;
        return EFI_SUCCESS;
      }

      MemoryBlock = TRUE;
      Count = 1;
      break;
    }

#ifdef OC_ARM64_QEMU_TCG
    if (!EFI_ERROR (Status) && OcProbeDecode (Instructions[Count], &Probe) != 0) {
      if (Count == 0) {
        Exit->Reason = Arm64TcgExitUnsupportedInstruction;
        return EFI_SUCCESS;
      }
      break;
    }
#endif
    if (EFI_ERROR (Status) ||
        ((Decoded.Kind != OcA64Add) && (Decoded.Kind != OcA64Sub) &&
         (Decoded.Kind != OcA64Adds) && (Decoded.Kind != OcA64Subs) &&
         (Decoded.Kind != OcA64Movz) && (Decoded.Kind != OcA64Movk) &&
         (Decoded.Kind != OcA64Nop) &&
#ifdef OC_ARM64_QEMU_TCG
         (Decoded.Kind != OcA64Adr) && (Decoded.Kind != OcA64Adrp) &&
         (Decoded.Kind != OcA64AddReg) && (Decoded.Kind != OcA64AddsReg) &&
         (Decoded.Kind != OcA64SubReg) && (Decoded.Kind != OcA64SubsReg) &&
         (Decoded.Kind != OcA64Ext) && (Decoded.Kind != OcA64MulHigh) && (Decoded.Kind != OcA64Div) && (Decoded.Kind != OcA64ShiftVar) && (Decoded.Kind != OcA64Ccmp) && (Decoded.Kind != OcA64Carry) && (Decoded.Kind != OcA64Madd) && (Decoded.Kind != OcA64Movn) && (Decoded.Kind != OcA64Csel) && (Decoded.Kind != OcA64Logic) && (Decoded.Kind != OcA64Bitfield) &&
#endif
         !OcA64IsBranch (Decoded.Kind)) ||
        ((Decoded.Kind == OcA64BCond) && (Decoded.BranchConsistent != 0)) ||
        (((Decoded.Kind == OcA64Movn) || (Decoded.Kind == OcA64Movz) || (Decoded.Kind == OcA64Movk)) &&
         ((Decoded.Auxiliary < 0) || (Decoded.Auxiliary > 3) ||
          ((Decoded.Width == 32) && (Decoded.Auxiliary > 1))))) {
      if (Count == 0) {
        Exit->Reason = Arm64TcgExitUnsupportedInstruction;
        return EFI_SUCCESS;
      }

      break;
    }

    ++Count;
    Address += 4;
    if (OcA64IsBranch (Decoded.Kind)) {
      break;
    }
  }

#ifdef OC_ARM64_QEMU_TCG
  // Generated blocks use the current CPU PC and resolved data span. Compare
  // instruction bytes on every lookup so guest code writes cannot reuse stale
  // translations. All execution is stopped during W^X transitions.
  for (BlockIndex = 0; BlockIndex < Runtime->CacheCount; ++BlockIndex) {
    OC_TCG_CACHE_ENTRY *Entry = &Runtime->Cache[BlockIndex];
    if (Entry->Count != Count) continue;
    UINTN Word;
    for (Word = 0; Word < Count && Entry->Words[Word] == Instructions[Word]; ++Word) {}
    if (Word == Count) break;
  }
  if (BlockIndex < Runtime->CacheCount) {
    ++Runtime->Stats.CacheHits;
  } else {
    ++Runtime->Stats.CacheMisses;
    Status = Arm64X64JitCodePagesMakeWritable (&Runtime->Code);
    if (EFI_ERROR (Status)) return Status;
    if (Runtime->CacheCount == OC_TCG_CACHE_ENTRIES) {
      OcTcgProbeResetBlocks ();
      Runtime->CacheCount = 0;
    }
    BlockIndex = Runtime->CacheCount;
    if (OcTcgProbePrepare ((VOID *)(UINTN)Runtime->Code.Base,
                            Runtime->Code.PageCount << EFI_PAGE_SHIFT,
                            Instructions, Count, (unsigned)BlockIndex) <= 0) {
      // The code buffer is full. Drop all blocks and retry once.
      OcTcgProbeResetBlocks ();
      Runtime->CacheCount = BlockIndex = 0;
      if (OcTcgProbePrepare ((VOID *)(UINTN)Runtime->Code.Base,
                              Runtime->Code.PageCount << EFI_PAGE_SHIFT,
                              Instructions, Count, 0) <= 0)
        return EFI_OUT_OF_RESOURCES;
    }
    Status = Arm64X64JitCodePagesMakeExecutable (&Runtime->Code);
    if (EFI_ERROR (Status)) {
      Runtime->CacheCount = 0;
      OcTcgProbeResetBlocks ();
      return Status;
    }
    gBS->CopyMem (Runtime->Cache[BlockIndex].Words, Instructions, Count * sizeof (UINT32));
    Runtime->Cache[BlockIndex].Count = Count;
    ++Runtime->CacheCount;
    ++Runtime->Stats.Translations;
  }
#else
  Status = Arm64X64JitCodePagesMakeWritable (&Runtime->Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (MemoryBlock) {
    Status = OcQemuEmitMemory (
               Instructions[0], (UINT8 *)(UINTN)Runtime->Code.Base,
               Runtime->Code.PageCount << EFI_PAGE_SHIFT, &Written
               );
  } else {
    Status = OcQemuEmitStraightBlock (
               Instructions, Count, (UINT8 *)(UINTN)Runtime->Code.Base,
               Runtime->Code.PageCount << EFI_PAGE_SHIFT, &Written
               );
  }
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Arm64X64JitCodePagesMakeExecutable (&Runtime->Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  ++Runtime->Stats.Translations;
  ++Runtime->Stats.CacheMisses;
#endif

  // x86 instruction and data caches are coherent.
#ifdef OC_ARM64_QEMU_TCG
  gBS->SetMem (&TcgState, sizeof (TcgState), 0);
  gBS->CopyMem (&TcgState, Cpu, sizeof (*Cpu));
  TcgState.ram = MemoryBlock ? DataSpan : Runtime->Config.GuestRam;
  TcgState.ram_size = MemoryBlock ? ((Decoded.Kind == OcA64Ldp || Decoded.Kind == OcA64Stp ? 2ULL : 1ULL) << Decoded.Width) : Runtime->Config.GuestRamSize;
  TcgState.address_bias = MemoryBlock ? DataAddress : Runtime->Config.GuestRamBase;
  OcTcgProbeExecute (&TcgState, (unsigned)BlockIndex);
  gBS->CopyMem (Cpu, &TcgState, sizeof (*Cpu));
  if (TcgState.fault) {
    Exit->Reason = Arm64TcgExitMemoryFault;
    Exit->Pc = Cpu->Pc;
    Exit->Far = TcgState.fault_address;
    return EFI_SUCCESS;
  }
#else
  if (MemoryBlock) {
    ((ARM64_MEMORY_FUNCTION)(UINTN)Runtime->Code.Base) (Cpu, DataSpan);
  } else {
    ((ARM64_STRAIGHT_FUNCTION)(UINTN)Runtime->Code.Base) (Cpu);
  }
#endif
  Exit->InstructionCount = (UINT32)Count;
  Exit->Pc = Cpu->Pc;
  Exit->Reason = Count == MaxInstructions ? Arm64TcgExitInstructionLimit : Arm64TcgExitBlockComplete;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgRuntimeDestroy (
  IN OUT ARM64_TCG_RUNTIME  **Runtime
  )
{
  EFI_STATUS Status;

  if (Runtime == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (*Runtime == NULL) {
    return EFI_SUCCESS;
  }

#ifdef OC_ARM64_QEMU_TCG
  if (*Runtime != mQemuOwner) return EFI_INVALID_PARAMETER;
  OcTcgProbeRelease ();
#endif
  Status = Arm64X64JitCodePagesFree (gBS, &(*Runtime)->Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->FreePool (*Runtime);
  if (!EFI_ERROR (Status)) {
#ifdef OC_ARM64_QEMU_TCG
    mQemuOwner = NULL;
#endif
    *Runtime = NULL;
  }

  return Status;
}
