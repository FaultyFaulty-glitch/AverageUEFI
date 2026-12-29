/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleA10Hardware.h"
#include "AppleA10MemoryMap.h"

static BOOLEAN
ValidRegion(MEMORY_REGION Region)
{
    return Region.Size != 0 &&
           !(Region.Base & 0xFFF) &&
           !(Region.Size & 0xFFF) &&
           Region.Base <= ~(UINT64)0 - Region.Size;
}

BOOLEAN
BuildAppleMemoryMap(
    MEMORY_REGION Ram,
    MEMORY_REGION Framebuffer,
    BOOLEAN EnableUart,
    A10_MAP_ENTRY *Map,
    UINTN *Count
)
{
    UINTN N = 0;
    UINTN I, J;

    if (!Map || !Count) {
        return FALSE;
    }

    *Count = 0;

    if (!ValidRegion(Ram) ||
        !ValidRegion(Framebuffer) ||
        Ram.Base != A10_DRAM_BASE) {
        return FALSE;
    }

    Map[N++] = (A10_MAP_ENTRY) {
        Ram.Base,
        Ram.Size,
        A10MapNormal
    };

    Map[N++] = (A10_MAP_ENTRY) {
        A10_AIC_BASE,
        A10_AIC_SIZE,
        A10MapDevice
    };

    if (EnableUart) {
        Map[N++] = (A10_MAP_ENTRY) {
            A10_UART_BASE,
            A10_UART_SIZE,
            A10MapDevice
        };
    }

    Map[N++] = (A10_MAP_ENTRY) {
        Framebuffer.Base,
        Framebuffer.Size,
        A10MapFramebuffer
    };

    for (I = 0; I < N; I++) {
        for (J = I + 1; J < N; J++) {
            if (Map[I].Base < Map[J].Base + Map[J].Size &&
                Map[J].Base < Map[I].Base + Map[I].Size) {
                return FALSE;
            }
        }
    }

    *Count = N;
    return TRUE;
}
