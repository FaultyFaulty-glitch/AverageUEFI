/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_A10_MMU_DESCRIPTORS_H
#define APPLE_A10_MMU_DESCRIPTORS_H

#include <Uefi.h>
#include <Library/ArmLib.h>
#include "AppleA10MemoryMap.h"

#define A10_MAX_MMU_DESCRIPTORS (A10_MAP_MAX_ENTRIES + 1)

EFI_STATUS
BuildAppleMmuDescriptors (
  MEMORY_REGION Ram,
  MEMORY_REGION Framebuffer,
  BOOLEAN EnableUart,
  ARM_MEMORY_REGION_DESCRIPTOR *Table,
  UINTN Capacity
  );

#endif
