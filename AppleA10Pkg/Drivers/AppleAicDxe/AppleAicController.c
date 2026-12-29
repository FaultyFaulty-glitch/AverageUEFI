/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleAicController.h"

STATIC AIC_HARDWARE mHardware;
STATIC BOOLEAN mReady;

BOOLEAN AppleAicControllerInitialize(
    AIC_REGISTER_READ Read,
    AIC_REGISTER_WRITE Write,
    VOID *Context
)
{
    if (mReady) {
        return FALSE;
    }

    if (!AicHardwareDiscover(
            &mHardware,
            Read,
            Write,
            Context)) {
        return FALSE;
    }

    if (!AicHardwarePrepare(&mHardware)) {
        return FALSE;
    }

    if (!AppleAicProtocolInitialize(
            mHardware.IrqCount,
            Write,
            Context)) {
        return FALSE;
    }

    mReady = TRUE;

    return TRUE;
}

BOOLEAN AppleAicControllerDispatch(
    EFI_SYSTEM_CONTEXT SystemContext
)
{
    UINT32 Event;

    if (!mReady) {
        return FALSE;
    }

    Event = AicHardwareReadEvent(&mHardware);

    return AppleAicProtocolDispatch(
        Event,
        SystemContext
    );
}
