/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <PiDxe.h>
#include <Protocol/Timer.h>
#include <Protocol/Cpu.h>
#include <Protocol/DebugSupport.h>

#include <Library/ArmLib.h>
#include <Library/BaseLib.h>
#include <Library/ArmGenericTimerCounterLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/PcdLib.h>
#include <Library/DebugLib.h>

#include "AppleTimerProtocol.h"

STATIC EFI_CPU_ARCH_PROTOCOL *mCpu;
STATIC EFI_EVENT mExitEvent;

STATIC UINT64
TimerRead (VOID *Context)
{
  (VOID)Context;

  return ArmGenericTimerGetSystemCount ();
}

STATIC VOID
TimerArm (
  VOID *Context,
  UINT64 Deadline
  )
{
  (VOID)Context;

  ArmGenericTimerSetCompareVal (Deadline);
  ArmGenericTimerSetTimerCtrlReg (1);
  ArmInstructionSynchronizationBarrier ();
}

STATIC VOID
TimerStop (VOID *Context)
{
  (VOID)Context;

  ArmGenericTimerSetTimerCtrlReg (0);
  ArmInstructionSynchronizationBarrier ();
}

// Serialize timer protocol operations using DXE TPL.

STATIC EFI_STATUS EFIAPI
RegisterHandler (
  EFI_TIMER_ARCH_PROTOCOL *This,
  EFI_TIMER_NOTIFY Notify
  )
{
  EFI_TPL OldTpl;
  EFI_STATUS Status;

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  Status = gAppleTimerProtocol.RegisterHandler (
    &gAppleTimerProtocol, Notify
    );

  gBS->RestoreTPL (OldTpl);

  return Status;
}

STATIC EFI_STATUS EFIAPI
SetPeriod (
  EFI_TIMER_ARCH_PROTOCOL *This,
  UINT64 Period
  )
{
  EFI_TPL OldTpl;
  EFI_STATUS Status;

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  Status = gAppleTimerProtocol.SetTimerPeriod (
    &gAppleTimerProtocol, Period
    );

  gBS->RestoreTPL (OldTpl);

  return Status;
}

STATIC EFI_STATUS EFIAPI
GetPeriod (
  EFI_TIMER_ARCH_PROTOCOL *This,
  UINT64 *Period
  )
{
  EFI_TPL OldTpl;
  EFI_STATUS Status;

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  Status = gAppleTimerProtocol.GetTimerPeriod (
    &gAppleTimerProtocol, Period
    );

  gBS->RestoreTPL (OldTpl);

  return Status;
}

STATIC EFI_STATUS EFIAPI
SoftInterrupt (
  EFI_TIMER_ARCH_PROTOCOL *This
  )
{
  return EFI_UNSUPPORTED;
}

STATIC EFI_TIMER_ARCH_PROTOCOL mTimer = {
  RegisterHandler,
  SetPeriod,
  GetPeriod,
  SoftInterrupt
};


STATIC VOID EFIAPI
TimerFiqHandler (
  CONST EFI_EXCEPTION_TYPE Type,
  CONST EFI_SYSTEM_CONTEXT Context
  )
{
  EFI_TPL OldTpl;
  UINTN Control;

  (VOID)Type;
  (VOID)Context;

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  Control = ArmGenericTimerGetTimerCtrlReg ();

  // ENABLE=1, IMASK=0, ISTATUS=1.
  if ((Control & 7) == 5) {
    if (!AppleTimerProtocolDispatch ()) {
      // Stop the timer if scheduling failed.
      gAppleTimerProtocol.SetTimerPeriod (
        &gAppleTimerProtocol, 0
        );
    }
  }

  // No GIC acknowledgement is required.
  // Programming the next compare value clears
  // the architectural timer's interrupt condition.

  gBS->RestoreTPL (OldTpl);
}

STATIC VOID EFIAPI
OnExitBootServices (
  EFI_EVENT Event,
  VOID *Context
  )
{
  EFI_TPL OldTpl;

  (VOID)Event;
  (VOID)Context;

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  gAppleTimerProtocol.SetTimerPeriod (
    &gAppleTimerProtocol, 0
    );

  mCpu->RegisterInterruptHandler (
    mCpu, EXCEPT_AARCH64_FIQ, NULL
    );

  gBS->RestoreTPL (OldTpl);
}

EFI_STATUS EFIAPI
AppleTimerFiqInitialize (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_HANDLE Handle = NULL;
  EFI_TPL OldTpl;
  UINT64 Frequency;
  VOID *Existing;

  APPLE_TIMER_BACKEND Backend = {
    TimerRead,
    TimerArm,
    TimerStop,
    NULL
  };

  // Never replace an existing system timer.
  Status = gBS->LocateProtocol (
    &gEfiTimerArchProtocolGuid,
    NULL,
    &Existing
    );

  if (!EFI_ERROR (Status)) {
    return EFI_ALREADY_STARTED;
  }

  if (Status != EFI_NOT_FOUND) {
    return Status;
  }

  Frequency = ArmGenericTimerGetTimerFreq ();

  if (!Frequency || Frequency > MAX_UINT32) {
    return EFI_UNSUPPORTED;
  }

  Status = gBS->LocateProtocol (
    &gEfiCpuArchProtocolGuid,
    NULL,
    (VOID **)&mCpu
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  // Require an unused architectural timer.
  if (ArmGenericTimerGetTimerCtrlReg () & 1) {
    gBS->RestoreTPL (OldTpl);
    return EFI_UNSUPPORTED;
  }

  Status = mCpu->RegisterInterruptHandler (
    mCpu,
    EXCEPT_AARCH64_FIQ,
    TimerFiqHandler
    );

  if (EFI_ERROR (Status)) {
    gBS->RestoreTPL (OldTpl);
    return Status;
  }

  if (!AppleTimerProtocolInitialize (
        (UINT32)Frequency, &Backend
        )) {
    Status = EFI_DEVICE_ERROR;
    goto RemoveHandler;
  }

  gBS->RestoreTPL (OldTpl);

  Status = gBS->CreateEvent (
    EVT_SIGNAL_EXIT_BOOT_SERVICES,
    TPL_NOTIFY,
    OnExitBootServices,
    NULL,
    &mExitEvent
    );

  if (EFI_ERROR (Status)) {
    goto Cleanup;
  }

  Status = SetPeriod (
    &mTimer,
    FixedPcdGet32 (PcdTimerPeriod)
    );

  if (EFI_ERROR (Status)) {
    goto CloseEvent;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (
    &Handle,
    &gEfiTimerArchProtocolGuid,
    &mTimer,
    NULL
    );

  if (EFI_ERROR (Status)) {
    goto CloseEvent;
  }

  DEBUG ((
    DEBUG_INFO,
    "AverageUEFI: Native FIQ timer initialized\n"
    ));

  return EFI_SUCCESS;

CloseEvent:
  gBS->CloseEvent (mExitEvent);

Cleanup:
  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);
  TimerStop (NULL);

RemoveHandler:
  if (EFI_ERROR (
        mCpu->RegisterInterruptHandler (
          mCpu, EXCEPT_AARCH64_FIQ, NULL
          ))) {
    CpuDeadLoop ();
  }

  gBS->RestoreTPL (OldTpl);

  return Status;
}
