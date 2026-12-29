/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleAicRegistry.h"
#include "AppleAicRegisters.h"

static BOOLEAN ValidSource(
    AIC_CONTROLLER *Aic,
    UINT32 Source
)
{
    return Aic && Aic->Write &&
           Source < Aic->IrqCount &&
           Source < AIC_MAX_IRQS;
}

static void SetMask(
    AIC_CONTROLLER *Aic,
    UINT32 Source,
    BOOLEAN Masked
)
{
    UINT32 Offset = Masked ?
        AIC_MASK_SET : AIC_MASK_CLR;

    Aic->Write(
        Aic->IoContext,
        Offset + AIC_MASK_OFFSET(Source),
        AIC_MASK_BIT(Source)
    );
}

BOOLEAN AicInitialize(
    AIC_CONTROLLER *Aic,
    UINT32 Count,
    AIC_REGISTER_WRITE Write,
    void *Context
)
{
    UINT32 I;

    if (!Aic || !Write ||
        !Count || Count > AIC_MAX_IRQS) {
        return FALSE;
    }

    Aic->IrqCount = Count;
    Aic->Write = Write;
    Aic->IoContext = Context;

    for (I = 0; I < Count; I++) {
        Aic->Entries[I].Handler = 0;
        Aic->Entries[I].Context = 0;
        Aic->Entries[I].Enabled = FALSE;
        Aic->Entries[I].InService = FALSE;

        SetMask(Aic, I, TRUE);
    }

    return TRUE;
}

BOOLEAN AicRegister(
    AIC_CONTROLLER *Aic,
    UINT32 Source,
    AIC_HANDLER Handler,
    void *Context
)
{
    AIC_IRQ_ENTRY *Entry;

    if (!ValidSource(Aic, Source)) {
        return FALSE;
    }

    Entry = &Aic->Entries[Source];

    if (Entry->InService || (Handler && Entry->Handler)) {
        return FALSE;
    }

    SetMask(Aic, Source, TRUE);

    Entry->Enabled = FALSE;
    Entry->Handler = Handler;
    Entry->Context = Handler ? Context : 0;

    return TRUE;
}

BOOLEAN AicSetEnabled(
    AIC_CONTROLLER *Aic,
    UINT32 Source,
    BOOLEAN Enabled
)
{
    if (!ValidSource(Aic, Source)) {
        return FALSE;
    }

    if (Enabled && !Aic->Entries[Source].Handler) {
        return FALSE;
    }

    Aic->Entries[Source].Enabled = Enabled;

    SetMask(Aic, Source,
        !Enabled || Aic->Entries[Source].InService);

    return TRUE;
}

BOOLEAN AicBegin(
    AIC_CONTROLLER *Aic,
    UINT32 Event,
    UINT32 *Source
)
{
    AIC_IRQ_ENTRY *Entry;

    if (!Aic || !AppleAicDecodeIrq(
            Event, Aic->IrqCount, Source)) {
        return FALSE;
    }

    Entry = &Aic->Entries[*Source];

    if (!Entry->Enabled ||
        !Entry->Handler ||
        Entry->InService) {
        SetMask(Aic, *Source, TRUE);
        return FALSE;
    }

    Entry->InService = TRUE;
    return TRUE;
}

BOOLEAN AicEnd(
    AIC_CONTROLLER *Aic,
    UINT32 Source
)
{
    AIC_IRQ_ENTRY *Entry;

    if (!ValidSource(Aic, Source)) {
        return FALSE;
    }

    Entry = &Aic->Entries[Source];

    if (!Entry->InService) {
        return FALSE;
    }

    Entry->InService = FALSE;

    SetMask(Aic, Source,
        !Entry->Enabled || !Entry->Handler);

    return TRUE;
}

BOOLEAN AicDispatch(
    AIC_CONTROLLER *Aic,
    UINT32 Event
)
{
    UINT32 Source;

    if (!AicBegin(Aic, Event, &Source)) {
        return FALSE;
    }

    Aic->Entries[Source].Handler(
        Source, Aic->Entries[Source].Context
    );

    if (Aic->Entries[Source].InService) {
        AicEnd(Aic, Source);
    }

    return TRUE;
}
