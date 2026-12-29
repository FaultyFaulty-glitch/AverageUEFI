/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Protocol/Cpu.h>
#include <Protocol/DebugSupport.h>
#include <Library/UefiLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define GICD 0x08000000UL
#define GICC 0x08010000UL

#define GIC_BANKS 9
#define TEST_SGI 15

STATIC volatile UINT32 mCalls;
STATIC volatile UINT32 mLastId;

STATIC VOID EFIAPI
FiqHandler (
  CONST EFI_EXCEPTION_TYPE Type,
  CONST EFI_SYSTEM_CONTEXT Context
  )
{
  UINT32 Ack;

  Ack = MmioRead32 (GICC + 0x0C);

  mLastId = Ack & 0x3FF;
  mCalls++;

  if (mLastId < 1020) {
    MmioWrite32 (GICC + 0x10, Ack);
  }
}

EFI_STATUS EFIAPI
UefiMain (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_CPU_ARCH_PROTOCOL *Cpu;
  EFI_STATUS Status;
  EFI_STATUS Remove;
  EFI_TPL OldTpl;

  UINT32 SavedEnable[GIC_BANKS];
  UINT32 SavedControl;
  UINT8 SavedPriority;
  UINT32 I;

  Print (L"AverageUEFI FIQ delivery probe\n\n");

  Status = gBS->LocateProtocol (
    &gEfiCpuArchProtocolGuid,
    NULL,
    (VOID **)&Cpu
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  // Only accept our known QEMU configuration.
  if (MmioRead32 (GICD + 4) != 8 ||
      MmioRead32 (GICD) != 1 ||
      MmioRead32 (GICD + 0x80) != 0 ||
      MmioRead32 (GICC) != 1 ||
      (MmioRead32 (GICD + 0x200) & 0xFFFF)) {
    gBS->RestoreTPL (OldTpl);
    Print (L"[FAIL] Unexpected GIC configuration\n");
    return EFI_UNSUPPORTED;
  }

  Status = Cpu->RegisterInterruptHandler (
    Cpu, EXCEPT_AARCH64_FIQ, FiqHandler
    );

  if (EFI_ERROR (Status)) {
    gBS->RestoreTPL (OldTpl);
    return Status;
  }

  SavedControl = MmioRead32 (GICC);
  SavedPriority = MmioRead8 (GICD + 0x400 + TEST_SGI);

  // Temporarily disable peripheral interrupts.
  for (I = 0; I < GIC_BANKS; I++) {
    SavedEnable[I] =
      MmioRead32 (GICD + 0x100 + I * 4);

    MmioWrite32 (
      GICD + 0x180 + I * 4,
      I == 0 ? 0xFFFF0000U : 0xFFFFFFFFU
      );
  }

  MmioWrite8 (GICD + 0x400 + TEST_SGI, 0x80);

  // Enable Group 0 FIQ routing.
  MmioWrite32 (GICC, SavedControl | (1U << 3));

  mCalls = 0;
  mLastId = 0xFFFFFFFF;

  if (MmioRead32 (GICC) & (1U << 3)) {
    // Generate SGI 15 for the current CPU.
    MmioWrite32 (
      GICD + 0xF00,
      (2U << 24) | TEST_SGI
      );

    // Allow only FIQ during this isolated test.
    __asm__ volatile (
      "dsb sy\n"
      "msr daifclr, #1\n"
      "isb\n"
      ::: "memory"
      );

    for (I = 0; I < 1000000 && mCalls == 0; I++) {
      __asm__ volatile ("nop");
    }

    __asm__ volatile (
      "msr daifset, #1\n"
      "isb\n"
      ::: "memory"
      );
  }

  // Clear any remaining pending test SGI.
  MmioWrite32 (GICD + 0xF1C, 1U << 24);

  // Restore original configuration.
  MmioWrite32 (GICC, SavedControl);
  MmioWrite8 (GICD + 0x400 + TEST_SGI, SavedPriority);

  for (I = 0; I < GIC_BANKS; I++) {
    MmioWrite32 (
      GICD + 0x100 + I * 4,
      SavedEnable[I]
      );
  }

  Remove = Cpu->RegisterInterruptHandler (
    Cpu, EXCEPT_AARCH64_FIQ, NULL
    );

  if (EFI_ERROR (Remove)) {
    while (TRUE) {
      __asm__ volatile ("nop");
    }
  }

  gBS->RestoreTPL (OldTpl);

  Print (L"FIQ handler calls: %u\n", mCalls);
  Print (L"Interrupt ID: %u\n", mLastId);
  Print (L"[OK] Original GIC configuration restored\n");

  if (mCalls != 1 || mLastId != TEST_SGI) {
    Print (L"[FAIL] FIQ delivery not verified\n");
    return EFI_DEVICE_ERROR;
  }

  Print (L"[OK] Genuine FIQ exception received\n");
  Print (L"[OK] Returned from exception handler\n");
  Print (L"\nFIQ delivery test passed!\n");

  return EFI_SUCCESS;
}
