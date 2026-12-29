#include "MemoryDiscovery.h"

static BOOLEAN
RegionEnd(MEMORY_REGION Region, UINT64 *End)
{
    if (!Region.Size ||
        Region.Base > ~(UINT64)0 - Region.Size) {
        return FALSE;
    }

    *End = Region.Base + Region.Size;
    return TRUE;
}

BOOLEAN
SelectMemoryRegion(
    MEMORY_REGION Ram,
    const MEMORY_REGION *Reserved,
    UINTN Count,
    UINT64 RequiredSize,
    UINT64 Alignment,
    UINT64 *Result
)
{
    UINT64 Limit, End, Candidate, Next;
    UINTN Index;

    if (!Result ||
        (Count && !Reserved) ||
        !RequiredSize ||
        !Alignment ||
        (Alignment & (Alignment - 1)) ||
        (RequiredSize & (Alignment - 1)) ||
        !RegionEnd(Ram, &Limit)) {
        return FALSE;
    }

    while (Limit >= Ram.Base &&
           Limit - Ram.Base >= RequiredSize) {

        Candidate = (Limit - RequiredSize)
                    & ~(Alignment - 1);

        if (Candidate < Ram.Base) {
            return FALSE;
        }

        Next = Limit;

        for (Index = 0; Index < Count; Index++) {
            if (!RegionEnd(Reserved[Index], &End)) {
                return FALSE;
            }

            if (Reserved[Index].Base <
                    Candidate + RequiredSize &&
                End > Candidate &&
                Reserved[Index].Base < Next) {
                Next = Reserved[Index].Base;
            }
        }

        if (Next == Limit) {
            *Result = Candidate;
            return TRUE;
        }

        Limit = Next;
    }

    return FALSE;
}
