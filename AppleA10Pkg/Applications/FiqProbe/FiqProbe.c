/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Protocol/Cpu.h>
#include <Protocol/DebugSupport.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define DAIF_IRQ (1ULL << 7)
#define DAIF_FIQ (1ULL << 6)

STATIC
UINT64
ReadDaif (VOID)
{
  UINT64 Value;

  __asm__ volatile (
    "mrs %0, daif"
    : "=r" (Value)
    :
    : "memory"
    );

  return Value;
}

STATIC
VOID
PrintState (
  CONST CHAR16 *Label,
  UINT64 Value
  )
{
  Print (
    L"%s: DAIF=0x%lx IRQ=%s FIQ=%s\n",
    Label,
    Value,
    (Value & DAIF_IRQ) ? L"masked" : L"enabled",
    (Value & DAIF_FIQ) ? L"masked" : L"enabled"
    );
}

EFI_STATUS
EFIAPI
UefiMain (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_CPU_ARCH_PROTOCOL *Cpu;
  EFI_TPL PreviousTpl;

  UINT64 Before;
  UINT64 During;
  UINT64 After;

  Print (L"AverageUEFI FIQ masking probe\n\n");

  Status = gBS->LocateProtocol (
    &gEfiCpuArchProtocolGuid,
    NULL,
    (VOID **)&Cpu
    );

  if (EFI_ERROR (Status)) {
    Print (L"[FAIL] CPU protocol: %r\n", Status);
    return Status;
  }

  Before = ReadDaif ();

  PreviousTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);
  During = ReadDaif ();
  gBS->RestoreTPL (PreviousTpl);

  After = ReadDaif ();

  PrintState (L"Before RaiseTPL", Before);
  PrintState (L"At TPL_HIGH_LEVEL", During);
  PrintState (L"After RestoreTPL", After);

  if ((During & (DAIF_IRQ | DAIF_FIQ)) !=
                (DAIF_IRQ | DAIF_FIQ)) {
    Print (L"\n[FAIL] Interrupt masking incomplete\n");
    return EFI_DEVICE_ERROR;
  }

  Print (L"\n[OK] IRQ masked at high TPL\n");
  Print (L"[OK] FIQ masked at high TPL\n");

  if ((Before & (DAIF_IRQ | DAIF_FIQ)) !=
      (After & (DAIF_IRQ | DAIF_FIQ))) {
    Print (L"[FAIL] Interrupt state changed\n");
    return EFI_DEVICE_ERROR;
  }

  Print (L"[OK] Interrupt state restored\n");
  Print (L"\nFIQ masking test passed!\n");

  return EFI_SUCCESS;
}
