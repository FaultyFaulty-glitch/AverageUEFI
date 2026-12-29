/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_TIMER_PROTOCOL_H
#define APPLE_TIMER_PROTOCOL_H

#include <Uefi.h>
#include <Protocol/Timer.h>

typedef UINT64 (*APPLE_TIMER_READ)(VOID *Context);

typedef VOID (*APPLE_TIMER_ARM)(
    VOID *Context,
    UINT64 Deadline
);

typedef VOID (*APPLE_TIMER_STOP)(VOID *Context);

typedef struct {
    APPLE_TIMER_READ Read;
    APPLE_TIMER_ARM Arm;
    APPLE_TIMER_STOP Stop;
    VOID *Context;
} APPLE_TIMER_BACKEND;

extern EFI_TIMER_ARCH_PROTOCOL gAppleTimerProtocol;

BOOLEAN AppleTimerProtocolInitialize(
    UINT32 Frequency,
    CONST APPLE_TIMER_BACKEND *Backend
);

BOOLEAN AppleTimerProtocolDispatch(VOID);

#endif
