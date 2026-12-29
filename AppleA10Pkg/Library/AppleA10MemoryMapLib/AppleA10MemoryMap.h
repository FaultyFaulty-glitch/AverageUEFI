/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_A10_MEMORY_MAP_H
#define APPLE_A10_MEMORY_MAP_H

#include "../MemoryDiscoveryLib/MemoryDiscovery.h"

typedef enum {
    A10MapNormal,
    A10MapDevice,
    A10MapFramebuffer
} A10_MAP_TYPE;

typedef struct {
    UINT64 Base;
    UINT64 Size;
    A10_MAP_TYPE Type;
} A10_MAP_ENTRY;

#define A10_MAP_MAX_ENTRIES 4

BOOLEAN
BuildAppleMemoryMap(
    MEMORY_REGION Ram,
    MEMORY_REGION Framebuffer,
    BOOLEAN EnableUart,
    A10_MAP_ENTRY *Map,
    UINTN *Count
);

#endif
