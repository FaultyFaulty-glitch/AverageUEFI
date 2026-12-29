/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_PROTOCOL_H
#define APPLE_AIC_PROTOCOL_H

#include <Uefi.h>
#include <Protocol/HardwareInterrupt.h>
#include "AppleAicRegistry.h"

extern EFI_HARDWARE_INTERRUPT_PROTOCOL
  gAppleAicProtocol;

BOOLEAN
AppleAicProtocolInitialize (
  UINT32 Count,
  AIC_REGISTER_WRITE Write,
  VOID *Context
  );

BOOLEAN
AppleAicProtocolDispatch (
  UINT32 Event,
  EFI_SYSTEM_CONTEXT SystemContext
  );

#endif
