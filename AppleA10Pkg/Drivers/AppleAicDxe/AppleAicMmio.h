/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_MMIO_H
#define APPLE_AIC_MMIO_H

#include <Uefi.h>

typedef struct {
    UINTN Base;
    UINT64 Size;
    BOOLEAN Ready;
    BOOLEAN Fault;
} AIC_MMIO;

BOOLEAN AicMmioInitialize(
    AIC_MMIO *Mmio,
    EFI_PHYSICAL_ADDRESS Base,
    UINT64 Size
);

UINT32 AicMmioRead(
    VOID *Context,
    UINT32 Offset
);

VOID AicMmioWrite(
    VOID *Context,
    UINT32 Offset,
    UINT32 Value
);

#endif
