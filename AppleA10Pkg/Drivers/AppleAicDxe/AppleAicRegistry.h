/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_REGISTRY_H
#define APPLE_AIC_REGISTRY_H

#include "AppleAicCore.h"

#define AIC_MAX_IRQS 1024

typedef void (*AIC_HANDLER)(
    UINT32 Source,
    void *Context
);

typedef void (*AIC_REGISTER_WRITE)(
    void *Context,
    UINT32 Offset,
    UINT32 Value
);

typedef struct {
    AIC_HANDLER Handler;
    void *Context;
    BOOLEAN Enabled;
    BOOLEAN InService;
} AIC_IRQ_ENTRY;

typedef struct {
    UINT32 IrqCount;
    AIC_REGISTER_WRITE Write;
    void *IoContext;
    AIC_IRQ_ENTRY Entries[AIC_MAX_IRQS];
} AIC_CONTROLLER;

BOOLEAN AicInitialize(
    AIC_CONTROLLER *Aic,
    UINT32 Count,
    AIC_REGISTER_WRITE Write,
    void *Context
);

BOOLEAN AicRegister(
    AIC_CONTROLLER *Aic,
    UINT32 Source,
    AIC_HANDLER Handler,
    void *Context
);

BOOLEAN AicSetEnabled(
    AIC_CONTROLLER *Aic,
    UINT32 Source,
    BOOLEAN Enabled
);

BOOLEAN AicDispatch(
    AIC_CONTROLLER *Aic,
    UINT32 Event
);

BOOLEAN AicBegin(
    AIC_CONTROLLER *Aic,
    UINT32 Event,
    UINT32 *Source
);

BOOLEAN AicEnd(
    AIC_CONTROLLER *Aic,
    UINT32 Source
);

#endif
