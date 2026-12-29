/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Library/IoLib.h>
#include "AppleAicMmio.h"

BOOLEAN AicMmioInitialize(
    AIC_MMIO *Mmio,
    EFI_PHYSICAL_ADDRESS Base,
    UINT64 Size
)
{
    if (!Mmio) {
        return FALSE;
    }

    Mmio->Ready = FALSE;
    Mmio->Fault = FALSE;

    if (!Base ||
        (Base & 0xFFF) ||
        (Size & 0xFFF) ||
        Size < 0x5000 ||
        Base > MAX_UINTN ||
        Size - 1 > MAX_UINTN - Base) {
        return FALSE;
    }

    Mmio->Base = (UINTN)Base;
    Mmio->Size = Size;
    Mmio->Ready = TRUE;

    return TRUE;
}

STATIC BOOLEAN ValidOffset(
    AIC_MMIO *Mmio,
    UINT32 Offset
)
{
    if (!Mmio) {
        return FALSE;
    }

    if (!Mmio->Ready ||
        (Offset & 3) ||
        Offset > Mmio->Size - 4) {
        Mmio->Fault = TRUE;
        return FALSE;
    }

    return TRUE;
}

UINT32 AicMmioRead(
    VOID *Context,
    UINT32 Offset
)
{
    AIC_MMIO *Mmio = Context;

    if (!ValidOffset(Mmio, Offset)) {
        return 0;
    }

    return MmioRead32(Mmio->Base + Offset);
}

VOID AicMmioWrite(
    VOID *Context,
    UINT32 Offset,
    UINT32 Value
)
{
    AIC_MMIO *Mmio = Context;

    if (!ValidOffset(Mmio, Offset)) {
        return;
    }

    MmioWrite32(Mmio->Base + Offset, Value);
}
