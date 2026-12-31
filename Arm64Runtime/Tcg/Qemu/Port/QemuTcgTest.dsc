## @file
# Standalone EDK II build check for the QEMU TCG port.
# SPDX-License-Identifier: GPL-2.0-or-later
##

[Defines]
  PLATFORM_NAME           = Arm64QemuTcgTest
  PLATFORM_GUID           = 12A5AB2D-1DD4-4B69-B1A8-5B0A45CC069C
  PLATFORM_VERSION        = 1.0
  DSC_SPECIFICATION       = 0x0001001B
  OUTPUT_DIRECTORY        = Build/Arm64QemuTcgTest
  SUPPORTED_ARCHITECTURES = X64
  BUILD_TARGETS           = DEBUG|RELEASE|NOOPT
  SKUID_IDENTIFIER        = DEFAULT

[LibraryClasses]
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLibRepStr/BaseMemoryLibRepStr.inf
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  RegisterFilterLib|MdePkg/Library/RegisterFilterLibNull/RegisterFilterLibNull.inf
  StackCheckLib|MdePkg/Library/StackCheckLibNull/StackCheckLibNull.inf
  UefiDriverEntryPoint|MdePkg/Library/UefiDriverEntryPoint/UefiDriverEntryPoint.inf
  OcArm64TcgRuntimeLib|OpenCorePkg/Arm64Runtime/Tcg/Arm64QemuRuntimeLib.inf
  OcArm64EfiRunnerLib|OpenCorePkg/Arm64Runtime/Loader/Arm64EfiRunnerLib.inf
  OcArm64QemuTcgLib|OpenCorePkg/Arm64Runtime/Tcg/Qemu/Port/QemuTcgLib.inf

[Components]
  OpenCorePkg/Arm64Runtime/Tcg/Qemu/Port/QemuTcgLib.inf
  OpenCorePkg/Arm64Runtime/Tcg/Arm64QemuRuntimeLib.inf
  OpenCorePkg/Arm64Runtime/OpenCore/Arm64BootProvider.inf
