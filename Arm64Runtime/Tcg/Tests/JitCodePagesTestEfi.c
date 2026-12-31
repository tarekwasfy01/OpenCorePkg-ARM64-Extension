/** @file
  EFI fixture for the x86-64 JIT code-page lifecycle.

  The base fixture tests native code pages. With ARM64_TCG_CAPTURE_TEST it
  also executes audited, pretranslated QEMU blocks against synthetic CPU state.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include <Uefi.h>

#include "../X64JitCodePages.h"
#include "../Arm64TcgRuntime.h"
#include "../GuestMemory.h"
#include "../Qemu/host/cpuinfo.h"

typedef UINT32 (EFIAPI *JIT_PROBE)(VOID);

EFI_BOOT_SERVICES *gBS;
EFI_STATUS EFIAPI OcTestVmappleEfiDisk (VOID);
extern UINTN mRuntimeFailureStage;
extern UINTN mConsoleTestStage;

#ifdef OC_AMBROSIA_SMOKE
EFI_STATUS EFIAPI Arm64TcgAmbrosiaSmoke (EFI_SYSTEM_TABLE *SystemTable);
#endif
EFI_STATUS EFIAPI Arm64TcgTestVirtualMemory (IN EFI_BOOT_SERVICES *Services);

EFI_STATUS
EFIAPI
Arm64TcgTestBlockIndex (
  VOID
  );

EFI_STATUS
EFIAPI
Arm64TcgTestA64Decode (
  VOID
  );

EFI_STATUS
EFIAPI
Arm64TcgTestScalarEmitter (
  IN OUT ARM64_X64_JIT_CODE_PAGES  *Code
  );

EFI_STATUS
EFIAPI
Arm64TcgTestRuntimeExecution (
  IN EFI_BOOT_SERVICES  *Services
  );

#ifdef ARM64_TCG_CAPTURE_TEST
#include "CapturedTcgBlock.h"

#define TCG_BLOCK_OFFSET  0x100
#define TCG_MEMORY_BLOCK_OFFSET  0x640
#define TCG_SCRATCH_PAGE         0x400A0000ULL
#define TCG_SCRATCH_OFFSET       0xC8
#define TCG_GUEST_PC      0x40080000ULL

// Layout offsets from the audited TB for this QEMU build.
typedef struct {
  UINT8   BeforeX2[0x50];
  UINT64  X2;
  UINT64  X3;
  UINT64  X4;
  UINT64  X5;
  UINT8   BeforePc[0x140 - 0x70];
  UINT64  Pc;
  UINT8   BeforeCarry[0x218 - 0x148];
  UINT32  Carry;
  UINT32  OverflowFlag;
  UINT32  NegativeFlag;
  UINT32  ZeroFlag;
} CAPTURED_ARM_STATE;

typedef struct {
  UINT64  ReadTag;
  UINT64  WriteTag;
  UINT64  CodeTag;
  UINTN   Addend;
} CAPTURED_TLB_ENTRY;

typedef struct {
  UINTN              Mask;
  CAPTURED_TLB_ENTRY *Table;
} CAPTURED_TLB_FAST;

typedef struct {
  CAPTURED_TLB_FAST   Fast;
  UINT8              BeforeEnv[0x60 - sizeof (CAPTURED_TLB_FAST)];
  CAPTURED_ARM_STATE  Arm;
} CAPTURED_CPU;

STATIC_ASSERT (OFFSET_OF (CAPTURED_CPU, Arm) == 0x60, "Unexpected TLB offsets");
STATIC_ASSERT (OFFSET_OF (CAPTURED_ARM_STATE, ZeroFlag) == 0x224, "Unexpected NZCV offsets");

typedef UINTN (__attribute__((sysv_abi)) *QEMU_TCG_PROLOGUE)(VOID *Env, CONST VOID *Block);

STATIC
EFI_STATUS
RunCapturedBlock (
  IN EFI_BOOT_SERVICES        *Services,
  IN ARM64_X64_JIT_CODE_PAGES *Code,
  IN UINT8                    *Buffer
  )
{
  STATIC CAPTURED_CPU        State;
  STATIC CAPTURED_TLB_ENTRY  Entry;
  EFI_PHYSICAL_ADDRESS       Ram;
  UINT64                     *Scratch;
  CAPTURED_ARM_STATE         *Env;
  EFI_STATUS                 Status;
  EFI_STATUS                 FreeStatus;
  UINTN                      Result;

  Status = Arm64X64JitCodePagesMakeWritable (Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Services->SetMem (&State, sizeof (State), 0);
  Env = &State.Arm;
  Env->Pc = TCG_GUEST_PC;
  Env->X2 = MAX_UINT64;
  Services->CopyMem (Buffer, (VOID *)mQemuPrologue, sizeof (mQemuPrologue));
  Services->CopyMem (Buffer + TCG_BLOCK_OFFSET, (VOID *)mQemuBlock, sizeof (mQemuBlock));
  Services->CopyMem (Buffer + TCG_MEMORY_BLOCK_OFFSET, (VOID *)mQemuMemoryBlock, sizeof (mQemuMemoryBlock));
  Status = Arm64X64JitCodePagesMakeExecutable (Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  ((QEMU_TCG_PROLOGUE)(UINTN)Buffer) (Env, Buffer + TCG_BLOCK_OFFSET);
  if ((Env->X2 != 0) || (Env->Carry != 1) || (Env->Pc != TCG_GUEST_PC + 12)) {
    return EFI_DEVICE_ERROR;
  }

  Ram = 0;
  Status = Services->AllocatePages (AllocateAnyPages, EfiLoaderData, 1, &Ram);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Scratch = (UINT64 *)(UINTN)(Ram + TCG_SCRATCH_OFFSET);
  *Scratch = 0;
  State.Fast.Table = &Entry;
  Entry.ReadTag = TCG_SCRATCH_PAGE;
  Entry.WriteTag = TCG_SCRATCH_PAGE;
  Entry.CodeTag = MAX_UINT64;
  Entry.Addend = (UINTN)Ram - TCG_SCRATCH_PAGE;
  Env->Pc = TCG_GUEST_PC + 0x24;
  Env->X3 = 0x7FFFFFFFFFFFFFFFULL;
  Result = ((QEMU_TCG_PROLOGUE)(UINTN)Buffer) (Env, Buffer + TCG_MEMORY_BLOCK_OFFSET);
  if ((Result == 0) || (*Scratch != Env->X3) || (Env->X5 != Env->X3) ||
      (Env->X4 != TCG_SCRATCH_PAGE + TCG_SCRATCH_OFFSET) || (Env->Pc != TCG_GUEST_PC + 0x38)) {
    Status = EFI_DEVICE_ERROR;
  } else {
    Entry.WriteTag = MAX_UINT64;
    *Scratch = 0;
    Env->Pc = TCG_GUEST_PC + 0x24;
    Result = ((QEMU_TCG_PROLOGUE)(UINTN)Buffer) (Env, Buffer + TCG_MEMORY_BLOCK_OFFSET);
    if ((Result != 0) || (*Scratch != 0)) {
      Status = EFI_DEVICE_ERROR;
    } else {
      // Permit the store but deny the following load. The patched slow path
      // must return without reading through an invalid TLB entry.
      Entry.WriteTag = TCG_SCRATCH_PAGE;
      Entry.ReadTag = MAX_UINT64;
      Env->Pc = TCG_GUEST_PC + 0x24;
      Result = ((QEMU_TCG_PROLOGUE)(UINTN)Buffer) (Env, Buffer + TCG_MEMORY_BLOCK_OFFSET);
      if ((Result != 0) || (*Scratch != Env->X3)) {
        Status = EFI_DEVICE_ERROR;
      }
    }
  }

  FreeStatus = Services->FreePages (Ram, 1);
  return EFI_ERROR (Status) ? Status : FreeStatus;
}
#endif

STATIC
BOOLEAN
HasProtection (
  IN ARM64_X64_JIT_CODE_PAGES  *Code,
  IN UINT64                    Expected
  )
{
  UINT64      Attributes;
  EFI_STATUS  Status;

  Status = Code->Attributes->GetMemoryAttributes (
                              Code->Attributes,
                              Code->Base,
                              EFI_PAGE_SIZE,
                              &Attributes
                              );
  return !EFI_ERROR (Status) &&
         ((Attributes & (EFI_MEMORY_RP | EFI_MEMORY_RO | EFI_MEMORY_XP)) == Expected);
}

EFI_STATUS
EFIAPI
EfiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  ARM64_X64_JIT_CODE_PAGES  Code;
  ARM64_TCG_RUNTIME_CONFIG Config;
  ARM64_TCG_RUNTIME        *Runtime;
  VOID                     *Resolved;
  UINT8                     *Buffer;
  EFI_STATUS                Status;
  EFI_STATUS                FreeStatus;
  STATIC CONST UINT8        Instructions[] = { 0xB8, 42, 0, 0, 0, 0xC3 };

  (VOID)ImageHandle;
  gBS = SystemTable->BootServices;
  Status = OcTestVmappleEfiDisk ();
  if (EFI_ERROR (Status)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL VMApple EFI disk adapter\r\n");
    return Status;
  }
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS VMApple EFI disk adapter\r\n");
  Status = Arm64TcgTestA64Decode ();
  if (EFI_ERROR (Status)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL QEMU A64 decoder\r\n");
    return Status;
  }

  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS QEMU A64 decoder\r\n");
  Status = Arm64TcgTestRuntimeExecution (SystemTable->BootServices);
  if (EFI_ERROR (Status)) {
    CHAR16 Message[] = L"FAIL EFI runtime execution 0000\r\n";
    CONST CHAR16 Hex[] = L"0123456789ABCDEF";
    UINTN Index;
    for (Index = 0; Index < 4; ++Index) {
      Message[27 + Index] = Hex[(mRuntimeFailureStage >> ((3 - Index) * 4)) & 15];
    }

    SystemTable->ConOut->OutputString (SystemTable->ConOut, Message);
    return Status;
  }

  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS EFI runtime execution\r\n");
#ifdef OC_ARM64_QEMU_TCG
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS QEMU TCG runtime backend\r\n");
#endif
  Status = Arm64TcgTestVirtualMemory (SystemTable->BootServices);
  if (EFI_ERROR (Status)) {
    CHAR16 Message[] = L"FAIL EFI virtual memory 0000\r\n";
    CONST CHAR16 Hex[] = L"0123456789ABCDEF";
    for (UINTN Index = 0; Index < 4; ++Index)
      Message[24 + Index] = Hex[(mConsoleTestStage >> ((3 - Index) * 4)) & 15];
    SystemTable->ConOut->OutputString (SystemTable->ConOut, Message);
    return Status;
  }
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS EFI virtual memory\r\n");
  Status = Arm64TcgTestBlockIndex ();
  if (EFI_ERROR (Status)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL TCG block index\r\n");
    return Status;
  }

  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS TCG block index\r\n");
  if ((cpuinfo_init () & (CPUINFO_ALWAYS | CPUINFO_SSE2)) != (CPUINFO_ALWAYS | CPUINFO_SSE2)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL QEMU host CPU detection\r\n");
    return EFI_UNSUPPORTED;
  }

  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS QEMU host CPU detection\r\n");
  SystemTable->BootServices->SetMem (&Code, sizeof (Code), 0);
  Status = Arm64X64JitCodePagesAllocate (SystemTable->BootServices, &Code, 1);
  if (EFI_ERROR (Status)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL JIT page allocation\r\n");
    return Status;
  }

  if (!HasProtection (&Code, EFI_MEMORY_XP)) {
    Status = EFI_ACCESS_DENIED;
    goto Finish;
  }

  Buffer = (UINT8 *)(UINTN)Code.Base;
  SystemTable->BootServices->SetMem (&Config, sizeof (Config), 0);
  Config.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  Config.StructureSize = sizeof (Config);
  Config.GuestRam = Buffer;
  Config.GuestRamSize = EFI_PAGE_SIZE;
#ifdef OC_ARM64_QEMU_TCG
  Config.CodeCachePageCount = 2;
#else
  Config.CodeCachePageCount = 1;
#endif
  if ((Arm64TcgValidateConfig (&Config) != EFI_SUCCESS) ||
      (Arm64TcgValidateConfig (NULL) != EFI_INVALID_PARAMETER)) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }

  Config.GuestRam = Buffer + 1;
  if (Arm64TcgValidateConfig (&Config) != EFI_INVALID_PARAMETER) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }

  Config.GuestRam = Buffer;
  Config.Reserved = 1;
  if (Arm64TcgValidateConfig (&Config) != EFI_INVALID_PARAMETER) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }

  Config.Reserved = 0;
  Config.GuestRamBase = 1;
  if (Arm64TcgValidateConfig (&Config) != EFI_INVALID_PARAMETER) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }
  Config.GuestRamBase = MAX_UINT64 & ~((UINT64)EFI_PAGE_MASK);
  if (Arm64TcgValidateConfig (&Config) != EFI_INVALID_PARAMETER) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }
  Config.GuestRamBase = 0;
  Config.AuxRam = Buffer;
  Config.AuxRamBase = 0x100000;
  Config.AuxRamSize = EFI_PAGE_SIZE;
  if (Arm64TcgValidateConfig (&Config) != EFI_INVALID_PARAMETER) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }
  Config.AuxRam = NULL;
  Config.AuxRamBase = 0;
  Config.AuxRamSize = 0;
  Runtime = NULL;
  if ((Arm64TcgRuntimeCreate (&Config, &Runtime) != EFI_SUCCESS) ||
      (Runtime == NULL) || (Arm64TcgRuntimeDestroy (&Runtime) != EFI_SUCCESS) ||
      (Runtime != NULL) ||
      (Arm64TcgRuntimeRunBlock (Runtime, NULL, 1, NULL) != EFI_INVALID_PARAMETER)) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }

  if ((Arm64TcgResolveSpan (&Config, EFI_PAGE_SIZE - 1, 1, &Resolved) != EFI_SUCCESS) ||
      (Resolved != Buffer + EFI_PAGE_SIZE - 1) ||
      (Arm64TcgResolveSpan (&Config, EFI_PAGE_SIZE - 1, 2, &Resolved) != EFI_BAD_BUFFER_SIZE) ||
      (Resolved != NULL) ||
      (Arm64TcgResolveSpan (&Config, MAX_UINT64, 1, &Resolved) != EFI_BAD_BUFFER_SIZE) ||
      (Arm64TcgResolveSpan (&Config, 0, 0, &Resolved) != EFI_INVALID_PARAMETER)) {
    Status = EFI_INVALID_PARAMETER;
    goto Finish;
  }

  SystemTable->BootServices->CopyMem (Buffer, (VOID *)Instructions, sizeof (Instructions));
  Status = Arm64X64JitCodePagesMakeExecutable (&Code);
  if (EFI_ERROR (Status) || !HasProtection (&Code, EFI_MEMORY_RO) ||
      (((JIT_PROBE)(UINTN)Code.Base) () != 42)) {
    Status = EFI_DEVICE_ERROR;
    goto Finish;
  }

  Status = Arm64X64JitCodePagesMakeWritable (&Code);
  if (EFI_ERROR (Status) || !HasProtection (&Code, EFI_MEMORY_XP)) {
    Status = EFI_ACCESS_DENIED;
    goto Finish;
  }

  Buffer[1] = 77;
  Status = Arm64X64JitCodePagesMakeExecutable (&Code);
  if (EFI_ERROR (Status) || !HasProtection (&Code, EFI_MEMORY_RO) ||
      (((JIT_PROBE)(UINTN)Code.Base) () != 77)) {
    Status = EFI_DEVICE_ERROR;
    goto Finish;
  }

#ifdef ARM64_TCG_CAPTURE_TEST
  Status = RunCapturedBlock (SystemTable->BootServices, &Code, Buffer);
  if (!EFI_ERROR (Status)) {
    SystemTable->ConOut->OutputString (
                           SystemTable->ConOut,
                           L"PASS QEMU TCG captured AArch64 blocks and guest RAM in EFI\r\n"
                           );
  }
  if (EFI_ERROR (Status)) {
    goto Finish;
  }
#endif

#ifdef OC_EFI_RUNNER_TEST
  extern EFI_STATUS EFIAPI Arm64TestEfiRunner (EFI_BOOT_SERVICES *Bs);
  Status = Arm64TestEfiRunner (SystemTable->BootServices);
  if (EFI_ERROR (Status)) goto Finish;
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS ARM64 EFI runner\r\n");
#endif

  Status = Arm64TcgTestScalarEmitter (&Code);
  if (!EFI_ERROR (Status)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS QEMU scalar EFI emission\r\n");
  }

Finish:
  FreeStatus = Arm64X64JitCodePagesFree (SystemTable->BootServices, &Code);
  if (EFI_ERROR (Status) || EFI_ERROR (FreeStatus)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL JIT page lifecycle\r\n");
    return EFI_ABORTED;
  }

  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS X64 JIT code-page lifecycle\r\n");
#ifdef OC_AMBROSIA_SMOKE
  Status = Arm64TcgAmbrosiaSmoke (SystemTable);
  if (EFI_ERROR (Status)) return Status;
#endif
  return EFI_SUCCESS;
}
