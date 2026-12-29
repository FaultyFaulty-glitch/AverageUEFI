/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Pi/PiMultiPhase.h>

#include <Library/ArmLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/HobLib.h>
#include <Library/PcdLib.h>

#include "AppleA10Hardware.h"
#include "AppleA10MmuDescriptors.h"
#include "EarlyFramebuffer.h"

#define QEMU_DRAM_BASE   0x40000000ULL
#define QEMU_PERIPH_BASE 0x08000000ULL
#define QEMU_PERIPH_SIZE 0x08000000ULL

#define MAP_CAPACITY 6

RETURN_STATUS EFIAPI
AppleA10MemInfoLibConstructor (
  VOID
  )
{
  UINT64 Size;
  VOID *Hob;

  Size = PcdGet64 (PcdSystemMemorySize);

  if (!Size) {
    return RETURN_INVALID_PARAMETER;
  }

  Hob = BuildGuidDataHob (
    &gArmVirtSystemMemorySizeGuid,
    &Size,
    sizeof (Size)
    );

  if (Hob == NULL) {
    return RETURN_OUT_OF_RESOURCES;
  }

  return RETURN_SUCCESS;
}

STATIC BOOLEAN
AppendRegion (
  ARM_MEMORY_REGION_DESCRIPTOR *Table,
  UINTN *Count,
  UINT64 Base,
  UINT64 Size,
  ARM_MEMORY_REGION_ATTRIBUTES Attributes
  )
{
  if (*Count >= MAP_CAPACITY - 1 ||
      !Size ||
      (Base & 0xFFF) ||
      (Size & 0xFFF) ||
      Base > MAX_UINT64 - Size) {
    return FALSE;
  }

  Table[*Count].PhysicalBase = Base;
  Table[*Count].VirtualBase = Base;
  Table[*Count].Length = Size;
  Table[*Count].Attributes = Attributes;

  (*Count)++;

  return TRUE;
}

VOID
ArmVirtGetMemoryMap (
  OUT ARM_MEMORY_REGION_DESCRIPTOR **VirtualMemoryMap
  )
{
  ARM_MEMORY_REGION_DESCRIPTOR Table[MAP_CAPACITY];
  ARM_MEMORY_REGION_DESCRIPTOR *Result;

  MEMORY_REGION Ram;
  MEMORY_REGION Framebuffer;

  EFI_STATUS Status;
  UINTN Count = 0;

  UINT64 FvBase;
  UINT64 FvSize;

  VOID *MemorySizeHob;
  VOID *Fdt;

  if (!VirtualMemoryMap) {
    return;
  }

  *VirtualMemoryMap = NULL;

  ZeroMem (Table, sizeof (Table));

  Ram.Base = PcdGet64 (PcdSystemMemoryBase);

  MemorySizeHob = GetFirstGuidHob (
    &gArmVirtSystemMemorySizeGuid
    );

  if (!MemorySizeHob ||
      GET_GUID_HOB_DATA_SIZE (MemorySizeHob) != sizeof (UINT64)) {
    return;
  }

  Ram.Size = *(UINT64 *)
    GET_GUID_HOB_DATA (MemorySizeHob);

  if (!Ram.Size ||
      Ram.Base > MAX_UINT64 - Ram.Size) {
    return;
  }

  Fdt = (VOID *)(UINTN)
    PcdGet64 (PcdDeviceTreeInitialBaseAddress);

  if (!Fdt) {
    return;
  }

  Status = DiscoverEarlyFramebuffer (
    Fdt, &Framebuffer
    );

  if (EFI_ERROR (Status)) {
    return;
  }

  // The framebuffer must not overlap allocatable RAM.
  if (Framebuffer.Base < Ram.Base + Ram.Size &&
      Ram.Base < Framebuffer.Base + Framebuffer.Size) {
    return;
  }

  if (Ram.Base == QEMU_DRAM_BASE) {

    // QEMU compatibility path. Use the same uncached framebuffer
    // memory type as the native descriptor path for visual regression tests.

    if (!AppendRegion (
          Table, &Count,
          Ram.Base, Ram.Size,
          ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK
          )) {
      return;
    }

    if (!AppendRegion (
          Table, &Count,
          QEMU_PERIPH_BASE, QEMU_PERIPH_SIZE,
          ARM_MEMORY_REGION_ATTRIBUTE_DEVICE
          )) {
      return;
    }

    if (!AppendRegion (
          Table, &Count,
          Framebuffer.Base, Framebuffer.Size,
          ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED
          )) {
      return;
    }

  } else if (Ram.Base == A10_DRAM_BASE) {

    // Apple A10 descriptor path.
    // UART remains disabled until its platform
    // implementation is ready.

    Status = BuildAppleMmuDescriptors (
      Ram,
      Framebuffer,
      FALSE,
      Table,
      MAP_CAPACITY
      );

    if (EFI_ERROR (Status)) {
      return;
    }

    while (Count < MAP_CAPACITY &&
           Table[Count].Length != 0) {
      Count++;
    }

    // A descriptor list must leave room for the firmware overlay
    // and a zero terminator.
    if (Count >= MAP_CAPACITY - 1) {
      return;
    }

  } else {
    // Unknown platform memory layout.
    return;
  }

  // Preserve the firmware volume's read-only mapping.
  FvBase = PcdGet64 (PcdFvBaseAddress);
  FvSize = FixedPcdGet32 (PcdFvSize);

  if (FvBase < Ram.Base ||
      FvSize > Ram.Size ||
      FvBase - Ram.Base > Ram.Size - FvSize) {
    return;
  }

  if (!AppendRegion (
        Table, &Count,
        FvBase, FvSize,
        ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK_RO
        )) {
    return;
  }

  // Required zero-filled descriptor terminator.
  ZeroMem (&Table[Count], sizeof (Table[Count]));

  Result = AllocatePool (sizeof (Table));

  if (!Result) {
    return;
  }

  CopyMem (Result, Table, sizeof (Table));

  *VirtualMemoryMap = Result;
}
