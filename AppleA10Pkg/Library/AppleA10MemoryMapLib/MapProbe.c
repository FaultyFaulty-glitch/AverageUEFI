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

  if (Table[0].Attributes != ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK ||
      Table[1].Attributes != ARM_MEMORY_REGION_ATTRIBUTE_DEVICE ||
      Table[2].Attributes != ARM_MEMORY_REGION_ATTRIBUTE_DEVICE ||
      Table[3].Attributes != ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED ||
      Table[I].PhysicalBase != 0 ||
      Table[I].VirtualBase != 0 ||
      Table[I].Attributes != 0) {
    return EFI_COMPROMISED_DATA;
  }

  // The production configuration does not enable UART.
  Status = BuildAppleMmuDescriptors (
    Ram, Fb, FALSE, Table, A10_MAX_MMU_DESCRIPTORS
    );
  if (EFI_ERROR (Status) ||
      Table[0].Length != Ram.Size ||
      Table[1].Attributes != ARM_MEMORY_REGION_ATTRIBUTE_DEVICE ||
      Table[2].PhysicalBase != Fb.Base ||
      Table[2].Length != Fb.Size ||
      Table[2].Attributes != ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED ||
      Table[3].Length != 0) {
    return EFI_COMPROMISED_DATA;
  }

  Status = BuildAppleMmuDescriptors (Ram, Fb, TRUE, Table, 4);
  if (Status != EFI_BUFFER_TOO_SMALL) {
    return EFI_COMPROMISED_DATA;
  }

  Status = BuildAppleMmuDescriptors (Ram, Ram, FALSE, Table,
                                    A10_MAX_MMU_DESCRIPTORS);
  if (Status != EFI_INVALID_PARAMETER) {
    return EFI_COMPROMISED_DATA;
  }

  Fb.Base++;
  Status = BuildAppleMmuDescriptors (Ram, Fb, FALSE, Table,
                                    A10_MAX_MMU_DESCRIPTORS);
  if (Status != EFI_INVALID_PARAMETER) {
    return EFI_COMPROMISED_DATA;
  }

  Fb.Base = MAX_UINT64 & ~0xFFFULL;
  Status = BuildAppleMmuDescriptors (Ram, Fb, FALSE, Table,
                                    A10_MAX_MMU_DESCRIPTORS);
  if (Status != EFI_INVALID_PARAMETER) {
    return EFI_COMPROMISED_DATA;
  }

  Print (L"\n[OK] Descriptor attributes and invalid-input checks\n");
  Print (L"\n[OK] Descriptor terminator verified\n");
  Print (L"[OK] A10 MMU descriptors generated\n");

  return EFI_SUCCESS;
}
