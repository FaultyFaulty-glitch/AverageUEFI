/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>
#include "AppleA10MmuDescriptors.h"

EFI_STATUS
EFIAPI
UefiMain (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  MEMORY_REGION Ram = {
    0x800000000ULL, 0x7F000000ULL
  };

  MEMORY_REGION Fb = {
    0x87F000000ULL, 0x400000ULL
  };

  ARM_MEMORY_REGION_DESCRIPTOR
    Table[A10_MAX_MMU_DESCRIPTORS];

  EFI_STATUS Status;
  UINTN I;

  Print (L"AverageUEFI A10 MMU descriptor probe\n\n");

  Status = BuildAppleMmuDescriptors (
    Ram, Fb, TRUE, Table,
    A10_MAX_MMU_DESCRIPTORS
    );

  if (EFI_ERROR (Status)) {
    Print (L"[FAIL] %r\n", Status);
    return Status;
  }

  for (I = 0; I < A10_MAP_MAX_ENTRIES; I++) {
    if (Table[I].Length == 0 ||
        Table[I].PhysicalBase != Table[I].VirtualBase) {
      return EFI_COMPROMISED_DATA;
    }

    Print (
      L"PA: 0x%lx  Size: 0x%lx  Attr: %u\n",
      Table[I].PhysicalBase,
      Table[I].Length,
      (UINT32)Table[I].Attributes
      );
  }

  if (Table[I].Length != 0) {
    return EFI_COMPROMISED_DATA;
  }

  Print (L"\n[OK] Descriptor terminator verified\n");
  Print (L"[OK] A10 MMU descriptors generated\n");

  return EFI_SUCCESS;
}
