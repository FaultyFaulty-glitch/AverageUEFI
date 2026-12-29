/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <PiDxe.h>
#include <Protocol/Timer.h>
#include <Protocol/HardwareInterrupt.h>

#include <Library/ArmLib.h>
#include <Library/BaseLib.h>
#include <Library/ArmGenericTimerCounterLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/PcdLib.h>
#include <Library/DebugLib.h>

#include "AppleTimerProtocol.h"

STATIC EFI_HARDWARE_INTERRUPT_PROTOCOL *mInterrupt;
STATIC EFI_EVENT mExitEvent;
STATIC UINT32 mTimerSource;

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
TimerInterrupt (
  HARDWARE_INTERRUPT_SOURCE Source,
  EFI_SYSTEM_CONTEXT Context
  )
{
  EFI_TPL OldTpl;

  OldTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);

  // ISTATUS: bit 2 of architectural timer control.
  if (ArmGenericTimerGetTimerCtrlReg () & 4) {
    AppleTimerProtocolDispatch ();
  }

  mInterrupt->EndOfInterrupt (
    mInterrupt, Source
    );

  gBS->RestoreTPL (OldTpl);
}

STATIC VOID EFIAPI
OnExitBootServices (
  EFI_EVENT Event,
  VOID *Context
  )
{
  SetPeriod (&mTimer, 0);

  mInterrupt->DisableInterruptSource (
    mInterrupt, mTimerSource
    );
}

EFI_STATUS EFIAPI
AppleTimerInitialize (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_HANDLE Handle;
  UINT64 Frequency;

  APPLE_TIMER_BACKEND Backend = {
    TimerRead,
    TimerArm,
    TimerStop,
    NULL
  };

  Frequency = ArmGenericTimerGetTimerFreq ();

  if (!Frequency || Frequency > MAX_UINT32) {
    return EFI_UNSUPPORTED;
  }

  Status = gBS->LocateProtocol (
    &gHardwareInterruptProtocolGuid,
    NULL,
    (VOID **)&mInterrupt
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (!AppleTimerProtocolInitialize (
        (UINT32)Frequency, &Backend
        )) {
    return EFI_DEVICE_ERROR;
  }

  mTimerSource = PcdGet32 (
    PcdArmArchTimerVirtIntrNum
    );

  Status = mInterrupt->RegisterInterruptSource (
    mInterrupt,
    mTimerSource,
    TimerInterrupt
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->CreateEvent (
    EVT_SIGNAL_EXIT_BOOT_SERVICES,
    TPL_NOTIFY,
    OnExitBootServices,
    NULL,
    &mExitEvent
    );

  if (EFI_ERROR (Status)) {
    goto Unregister;
  }

  Status = SetPeriod (
    &mTimer,
    FixedPcdGet32 (PcdTimerPeriod)
    );

  if (EFI_ERROR (Status)) {
    goto CloseEvent;
  }

  Handle = NULL;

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
    "AverageUEFI: AppleTimerDxe initialized\n"
    ));

  return EFI_SUCCESS;

CloseEvent:
  SetPeriod (&mTimer, 0);
  gBS->CloseEvent (mExitEvent);

Unregister:
  mInterrupt->RegisterInterruptSource (
    mInterrupt, mTimerSource, NULL
    );

  return Status;
}
