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
#define TIMER_IRQ 30
#define TARGET_TICKS 5

#define READ_REG(Reg, Value) \
  __asm__ volatile ("mrs %0, " #Reg : "=r" (Value))

#define WRITE_REG(Reg, Value) \
  __asm__ volatile ("msr " #Reg ", %0\nisb" \
    :: "r" ((UINT64)(Value)) : "memory")

STATIC volatile UINT32 mTicks;
STATIC volatile BOOLEAN mUnexpected;
STATIC UINT64 mInterval;

STATIC VOID EFIAPI
TimerFiqHandler (
  CONST EFI_EXCEPTION_TYPE Type,
  CONST EFI_SYSTEM_CONTEXT Context
  )
{
  UINT32 Ack;
  UINT32 Id;

  Ack = MmioRead32 (GICC + 0x0C);
  Id = Ack & 0x3FF;

  if (Id == TIMER_IRQ) {
    mTicks++;

    if (mTicks < TARGET_TICKS) {
      WRITE_REG (cntp_tval_el0, mInterval);
    } else {
      WRITE_REG (cntp_ctl_el0, 0);
    }
  } else {
    mUnexpected = TRUE;
    WRITE_REG (cntp_ctl_el0, 0);
  }

  if (Id < 1020) {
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
  EFI_TPL OldTpl;

  UINT32 SavedEnable[GIC_BANKS];
  UINT32 SavedControl;
  UINT8 SavedPriority;

  UINT64 SavedTimerControl;
  UINT64 SavedCompare;
  UINT64 Frequency;
  UINT64 CurrentEl;
  UINT64 Start;
  UINT64 Now;

  UINT32 I;

  Print (L"AverageUEFI periodic FIQ timer probe\n\n");

  READ_REG (CurrentEL, CurrentEl);

  if (CurrentEl != 4) {
    Print (L"[FAIL] Expected EL1\n");
    return EFI_UNSUPPORTED;
  }

  Status = gBS->LocateProtocol (
    &gEfiCpuArchProtocolGuid,
    NULL,
    (VOID **)&Cpu
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  READ_REG (cntp_ctl_el0, SavedTimerControl);
  READ_REG (cntp_cval_el0, SavedCompare);
  READ_REG (cntfrq_el0, Frequency);

  // Accept only the known virtual test platform,
  // with an unused physical timer.
  if (MmioRead32 (GICD + 4) != 8 ||
      MmioRead32 (GICD) != 1 ||
      MmioRead32 (GICD + 0x80) != 0 ||
      MmioRead32 (GICC) != 1 ||
      (SavedTimerControl & 1) ||
      (MmioRead32 (GICD + 0x200) &
        (0xFFFFU | (1U << TIMER_IRQ))) ||
      (MmioRead32 (GICD + 0x300) &
        (1U << TIMER_IRQ)) ||
      Frequency < 100) {
    gBS->RestoreTPL (OldTpl);
    Print (L"[FAIL] Unexpected timer configuration\n");
    return EFI_UNSUPPORTED;
  }

  Status = Cpu->RegisterInterruptHandler (
    Cpu, EXCEPT_AARCH64_FIQ, TimerFiqHandler
    );

  if (EFI_ERROR (Status)) {
    gBS->RestoreTPL (OldTpl);
    return Status;
  }

  SavedControl = MmioRead32 (GICC);
  SavedPriority = MmioRead8 (
    GICD + 0x400 + TIMER_IRQ
    );

  // Isolate the test timer from other interrupts.
  for (I = 0; I < GIC_BANKS; I++) {
    SavedEnable[I] =
      MmioRead32 (GICD + 0x100 + I * 4);

    MmioWrite32 (
      GICD + 0x180 + I * 4,
      I == 0 ? 0xFFFF0000U : 0xFFFFFFFFU
      );
  }

  mTicks = 0;
  mUnexpected = FALSE;
  mInterval = Frequency / 100;

  MmioWrite8 (GICD + 0x400 + TIMER_IRQ, 0x80);
  MmioWrite32 (GICD + 0x100, 1U << TIMER_IRQ);
  MmioWrite32 (GICC, SavedControl | (1U << 3));

  if (MmioRead32 (GICC) & (1U << 3)) {
    READ_REG (cntpct_el0, Start);

    WRITE_REG (cntp_tval_el0, mInterval);
    WRITE_REG (cntp_ctl_el0, 1);

    __asm__ volatile (
      "dsb sy\nmsr daifclr, #1\nisb"
      ::: "memory"
      );

    do {
      READ_REG (cntpct_el0, Now);
    } while (
      mTicks < TARGET_TICKS &&
      !mUnexpected &&
      Now - Start < Frequency
      );

    __asm__ volatile (
      "msr daifset, #1\nisb"
      ::: "memory"
      );
  }

  // Stop the test and restore the original timer.
  WRITE_REG (cntp_ctl_el0, 0);

  MmioWrite32 (GICD + 0x180, 1U << TIMER_IRQ);
  MmioWrite32 (GICD + 0x280, 1U << TIMER_IRQ);
  MmioWrite32 (GICC, SavedControl);

  MmioWrite8 (
    GICD + 0x400 + TIMER_IRQ,
    SavedPriority
    );

  WRITE_REG (cntp_cval_el0, SavedCompare);
  WRITE_REG (cntp_ctl_el0, SavedTimerControl & 3);

  for (I = 0; I < GIC_BANKS; I++) {
    MmioWrite32 (
      GICD + 0x100 + I * 4,
      SavedEnable[I]
      );
  }

  Status = Cpu->RegisterInterruptHandler (
    Cpu, EXCEPT_AARCH64_FIQ, NULL
    );

  if (EFI_ERROR (Status)) {
    while (TRUE) {
      __asm__ volatile ("nop");
    }
  }

  gBS->RestoreTPL (OldTpl);

  Print (L"Timer frequency: %lu Hz\n", Frequency);
  Print (L"Timer interval: %lu ticks\n", mInterval);
  Print (L"FIQ timer events: %u\n", mTicks);

  if (mUnexpected || mTicks != TARGET_TICKS) {
    Print (L"[FAIL] Periodic FIQ delivery\n");
    return EFI_DEVICE_ERROR;
  }

  Print (L"[OK] Five timer FIQs received\n");
  Print (L"[OK] Timer successfully rearmed\n");
  Print (L"[OK] Original configuration restored\n");
  Print (L"\nPeriodic FIQ timer test passed!\n");

  return EFI_SUCCESS;
}
