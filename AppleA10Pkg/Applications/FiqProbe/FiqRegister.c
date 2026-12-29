/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Protocol/Cpu.h>
#include <Protocol/DebugSupport.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>

STATIC VOID EFIAPI
TestFiqHandler (
  CONST EFI_EXCEPTION_TYPE InterruptType,
  CONST EFI_SYSTEM_CONTEXT SystemContext
  )
{
  (VOID)InterruptType;
  (VOID)SystemContext;
}

EFI_STATUS EFIAPI
UefiMain (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_CPU_ARCH_PROTOCOL *Cpu;
  EFI_STATUS Status;
  EFI_STATUS Duplicate;
  EFI_STATUS Remove;
  EFI_TPL OldTpl;

  Print (L"AverageUEFI FIQ registration probe\n\n");

  Status = gBS->LocateProtocol (
    &gEfiCpuArchProtocolGuid,
    NULL,
    (VOID **)&Cpu
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Keep IRQ and FIQ masked throughout the test.
  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  Status = Cpu->RegisterInterruptHandler (
    Cpu, EXCEPT_AARCH64_FIQ, TestFiqHandler
    );

  if (EFI_ERROR (Status)) {
    gBS->RestoreTPL (OldTpl);
    Print (L"[FAIL] Registration: %r\n", Status);
    return Status;
  }

  Duplicate = Cpu->RegisterInterruptHandler (
    Cpu, EXCEPT_AARCH64_FIQ, TestFiqHandler
    );

  Remove = Cpu->RegisterInterruptHandler (
    Cpu, EXCEPT_AARCH64_FIQ, NULL
    );

  // Never unload with our callback still registered.
  if (EFI_ERROR (Remove)) {
    while (TRUE) {
      __asm__ volatile ("nop");
    }
  }

  gBS->RestoreTPL (OldTpl);

  Print (L"[OK] FIQ handler registered\n");

  if (Duplicate != EFI_ALREADY_STARTED) {
    Print (L"[FAIL] Duplicate registration: %r\n",
           Duplicate);
    return EFI_DEVICE_ERROR;
  }

  Print (L"[OK] Duplicate registration rejected\n");
  Print (L"[OK] FIQ handler unregistered\n");
  Print (L"\nFIQ registration test passed!\n");

  return EFI_SUCCESS;
}
