/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleAicHardware.h"
#include "AppleAicRegisters.h"

BOOLEAN AicHardwareDiscover(
    AIC_HARDWARE *Hardware,
    AIC_REGISTER_READ Read,
    AIC_REGISTER_WRITE Write,
    void *Context
)
{
    UINT32 Count;
    UINT32 Cpu;

    if (!Hardware || !Read || !Write) {
        return FALSE;
    }

    Count = Read(Context, AIC_INFO) & 0xFFFFU;
    Cpu = Read(Context, AIC_WHOAMI);

    if (!Count || Count > AIC_MAX_IRQS ||
        Cpu >= 32) {
        return FALSE;
    }

    Hardware->IrqCount = Count;
    Hardware->CpuId = Cpu;
    Hardware->CpuTarget = 1U << Cpu;
    Hardware->Read = Read;
    Hardware->Write = Write;
    Hardware->Context = Context;

    return TRUE;
}

BOOLEAN AicHardwarePrepare(
    AIC_HARDWARE *Hardware
)
{
    UINT32 I;
    UINT32 Remaining;
    UINT32 Mask;

    if (!Hardware ||
        !Hardware->Write ||
        !Hardware->IrqCount ||
        Hardware->IrqCount > AIC_MAX_IRQS ||
        Hardware->CpuId >= 32 ||
        Hardware->CpuTarget !=
            (1U << Hardware->CpuId)) {
        return FALSE;
    }

    // Mask all interrupt sources first.
    for (I = 0; I < Hardware->IrqCount; I += 32) {
        Remaining = Hardware->IrqCount - I;

        Mask = Remaining >= 32
            ? 0xFFFFFFFFU
            : (1U << Remaining) - 1U;

        Hardware->Write(
            Hardware->Context,
            AIC_MASK_SET + AIC_MASK_OFFSET(I),
            Mask
        );
    }

    // Route peripheral interrupts to the boot CPU.
    for (I = 0; I < Hardware->IrqCount; I++) {
        Hardware->Write(
            Hardware->Context,
            AIC_TARGET + I * 4,
            Hardware->CpuTarget
        );
    }

    return TRUE;
}

UINT32 AicHardwareReadEvent(
    AIC_HARDWARE *Hardware
)
{
    if (!Hardware || !Hardware->Read) {
        return 0;
    }

    return Hardware->Read(
        Hardware->Context,
        AIC_EVENT
    );
}
