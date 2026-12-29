/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_CONTROLLER_H
#define APPLE_AIC_CONTROLLER_H

#include "AppleAicHardware.h"
#include "AppleAicProtocol.h"

BOOLEAN AppleAicControllerInitialize(
    AIC_REGISTER_READ Read,
    AIC_REGISTER_WRITE Write,
    VOID *Context
);

BOOLEAN AppleAicControllerDispatch(
    EFI_SYSTEM_CONTEXT SystemContext
);

#endif
