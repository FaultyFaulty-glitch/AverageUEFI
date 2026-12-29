/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleA10MmuDescriptors.h"
#include <Library/BaseMemoryLib.h>

EFI_STATUS
BuildAppleMmuDescriptors (
  MEMORY_REGION Ram,
  MEMORY_REGION Framebuffer,
  BOOLEAN EnableUart,
  ARM_MEMORY_REGION_DESCRIPTOR *Table,
  UINTN Capacity
  )
{
  A10_MAP_ENTRY Map[A10_MAP_MAX_ENTRIES];
  UINTN Count;
  UINTN Index;

  if (Table == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (!BuildAppleMemoryMap (
         Ram, Framebuffer, EnableUart,
         Map, &Count
         )) {
    return EFI_INVALID_PARAMETER;
  }

  if (Capacity < Count + 1) {
    return EFI_BUFFER_TOO_SMALL;
  }

  ZeroMem (Table, (Count + 1) * sizeof (*Table));

  for (Index = 0; Index < Count; Index++) {
    Table[Index].PhysicalBase = Map[Index].Base;
    Table[Index].VirtualBase  = Map[Index].Base;
    Table[Index].Length       = Map[Index].Size;

    switch (Map[Index].Type) {
      case A10MapNormal:
        Table[Index].Attributes =
          ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK;
        break;

      case A10MapDevice:
        Table[Index].Attributes =
          ARM_MEMORY_REGION_ATTRIBUTE_DEVICE;
        break;

      case A10MapFramebuffer:
        Table[Index].Attributes =
          ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED;
        break;

      default:
        return EFI_UNSUPPORTED;
    }
  }

  return EFI_SUCCESS;
}
