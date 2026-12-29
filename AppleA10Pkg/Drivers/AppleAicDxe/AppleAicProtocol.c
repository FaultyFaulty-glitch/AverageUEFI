/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Protocol/HardwareInterrupt.h>
#include "AppleAicRegistry.h"

STATIC AIC_CONTROLLER mAic;

STATIC HARDWARE_INTERRUPT_HANDLER
  mHandlers[AIC_MAX_IRQS];

STATIC VOID
RegistryCallback (
  UINT32 Source,
  VOID *Context
  )
{
  // The UEFI dispatch path supplies the CPU context.
  (VOID)Source;
  (VOID)Context;
}

STATIC EFI_STATUS EFIAPI
RegisterSource (
  EFI_HARDWARE_INTERRUPT_PROTOCOL *This,
  HARDWARE_INTERRUPT_SOURCE Source,
  HARDWARE_INTERRUPT_HANDLER Handler
  )
{
  if (Source >= mAic.IrqCount) {
    return EFI_UNSUPPORTED;
  }

  if (Handler && mHandlers[Source]) {
    return EFI_ALREADY_STARTED;
  }

  if (!Handler && !mHandlers[Source]) {
    return EFI_INVALID_PARAMETER;
  }

  if (!AicRegister (
         &mAic, (UINT32)Source,
         Handler ? RegistryCallback : NULL,
         NULL
         )) {
    return EFI_DEVICE_ERROR;
  }

  mHandlers[Source] = Handler;

  if (Handler &&
      !AicSetEnabled (&mAic, (UINT32)Source, TRUE)) {
    return EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
EnableSource (
  EFI_HARDWARE_INTERRUPT_PROTOCOL *This,
  HARDWARE_INTERRUPT_SOURCE Source
  )
{
  if (Source >= mAic.IrqCount) {
    return EFI_UNSUPPORTED;
  }

  return AicSetEnabled (&mAic, (UINT32)Source, TRUE)
    ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}

STATIC EFI_STATUS EFIAPI
DisableSource (
  EFI_HARDWARE_INTERRUPT_PROTOCOL *This,
  HARDWARE_INTERRUPT_SOURCE Source
  )
{
  if (Source >= mAic.IrqCount) {
    return EFI_UNSUPPORTED;
  }

  return AicSetEnabled (&mAic, (UINT32)Source, FALSE)
    ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}

STATIC EFI_STATUS EFIAPI
GetSourceState (
  EFI_HARDWARE_INTERRUPT_PROTOCOL *This,
  HARDWARE_INTERRUPT_SOURCE Source,
  BOOLEAN *State
  )
{
  if (State == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (Source >= mAic.IrqCount) {
    return EFI_UNSUPPORTED;
  }

  *State = mAic.Entries[Source].Enabled;
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
EndSource (
  EFI_HARDWARE_INTERRUPT_PROTOCOL *This,
  HARDWARE_INTERRUPT_SOURCE Source
  )
{
  if (Source >= mAic.IrqCount) {
    return EFI_UNSUPPORTED;
  }

  return AicEnd (&mAic, (UINT32)Source)
    ? EFI_SUCCESS : EFI_NOT_READY;
}

EFI_HARDWARE_INTERRUPT_PROTOCOL
gAppleAicProtocol = {
  RegisterSource,
  EnableSource,
  DisableSource,
  GetSourceState,
  EndSource
};

BOOLEAN
AppleAicProtocolInitialize (
  UINT32 Count,
  AIC_REGISTER_WRITE Write,
  VOID *Context
  )
{
  UINT32 I;

  if (!AicInitialize (&mAic, Count, Write, Context)) {
    return FALSE;
  }

  for (I = 0; I < Count; I++) {
    mHandlers[I] = NULL;
  }

  return TRUE;
}

BOOLEAN
AppleAicProtocolDispatch (
  UINT32 Event,
  EFI_SYSTEM_CONTEXT SystemContext
  )
{
  UINT32 Source;

  if (!AicBegin (&mAic, Event, &Source)) {
    return FALSE;
  }

  mHandlers[Source] (Source, SystemContext);

  return TRUE;
}
