/*
 * Single-CPU VMApple device composition.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_VMAPPLE_MACHINE_H
#define OC_VMAPPLE_MACHINE_H
#include "../../Tcg/Arm64TcgRuntime.h"
#include "ConfigPage.h"
#include "../Mmio/Pl011.h"
#include "../Mmio/AvpRtc.h"
#include "../Mmio/Bdif.h"

typedef struct {
  int (*read_disk)(void *context, unsigned disk, UINT64 offset, void *buffer, size_t length);
  void *disk_context;
  UINT64 (*microseconds)(void *context);
  void *clock_context;
  void (*serial_write)(void *context, uint8_t byte);
  void *serial_context;
} OcVmappleHost;

typedef struct {
  ARM64_TCG_RUNTIME_CONFIG Memory;
  OcVmappleHost Host;
  OcMmioBus Bus;
  OcGicV3 Gic;
  OcPl011 Uart;
  OcAvpRtc Rtc;
  OcBdif Disk;
  UINT64 DiskReads, DiskFailures;
} OcVmappleMachine;

/* Attach devices to a created runtime. Machine and host callbacks must remain
 * alive until detached or the runtime is destroyed. Memory must describe the
 * VMApple RAM, firmware and config windows. Initialize EL1 separately.
 */
EFI_STATUS
OcVmappleMachineAttach(OcVmappleMachine *machine, ARM64_TCG_RUNTIME *runtime,
                       const ARM64_TCG_RUNTIME_CONFIG *memory, const OcVmappleHost *host);
#endif
