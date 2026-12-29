#ifndef AVERAGE_MEMORY_DISCOVERY_H
#define AVERAGE_MEMORY_DISCOVERY_H

#ifdef AVERAGE_HOST_TEST
#include <stdint.h>
#include <stddef.h>
typedef uint64_t UINT64;
typedef size_t UINTN;
typedef int BOOLEAN;
#define TRUE 1
#define FALSE 0
#else
#include <Base.h>
#endif

typedef struct {
    UINT64 Base;
    UINT64 Size;
} MEMORY_REGION;

BOOLEAN
SelectMemoryRegion(
    MEMORY_REGION Ram,
    const MEMORY_REGION *Reserved,
    UINTN Count,
    UINT64 RequiredSize,
    UINT64 Alignment,
    UINT64 *Result
);

#endif
