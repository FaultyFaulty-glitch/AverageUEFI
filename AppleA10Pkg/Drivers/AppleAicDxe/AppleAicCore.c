/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleAicRegisters.h"
#include "AppleAicCore.h"

BOOLEAN
AppleAicDecodeIrq(
    UINT32 Event,
    UINT32 IrqCount,
    UINT32 *Source
)
{
    UINT32 Number;

    if (!Source || !IrqCount || IrqCount > 1024) {
        return FALSE;
    }

    // Initial implementation: single-die,
    // ordinary hardware interrupts only.
    if ((Event >> 24) != 0 ||
        AIC_EVENT_TYPE(Event) != AIC_EVENT_IRQ) {
        return FALSE;
    }

    Number = AIC_EVENT_NUM(Event);

    if (Number >= IrqCount) {
        return FALSE;
    }

    *Source = Number;
    return TRUE;
}
