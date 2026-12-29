/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_HARDWARE_H
#define APPLE_AIC_HARDWARE_H

#include "AppleAicRegistry.h"

typedef UINT32 (*AIC_REGISTER_READ)(
    void *Context,
    UINT32 Offset
);

typedef struct {
    UINT32 IrqCount;
    UINT32 CpuId;
    UINT32 CpuTarget;

    AIC_REGISTER_READ Read;
    AIC_REGISTER_WRITE Write;

    void *Context;
} AIC_HARDWARE;

BOOLEAN AicHardwareDiscover(
    AIC_HARDWARE *Hardware,
    AIC_REGISTER_READ Read,
    AIC_REGISTER_WRITE Write,
    void *Context
);

BOOLEAN AicHardwarePrepare(
    AIC_HARDWARE *Hardware
);

UINT32 AicHardwareReadEvent(
    AIC_HARDWARE *Hardware
);

#endif
