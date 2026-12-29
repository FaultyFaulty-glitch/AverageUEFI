/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_TIMER_CORE_H
#define APPLE_TIMER_CORE_H

#ifdef AVERAGE_HOST_TEST
#include <stdint.h>

typedef uint64_t UINT64;
typedef uint32_t UINT32;
typedef int BOOLEAN;

#define TRUE 1
#define FALSE 0
#else
#include <Base.h>
#endif

BOOLEAN AppleTimerPeriodToTicks(
    UINT64 Period,
    UINT32 Frequency,
    UINT64 *Ticks
);

BOOLEAN AppleTimerAdvance(
    UINT64 Now,
    UINT64 Deadline,
    UINT64 Interval,
    UINT64 *NextDeadline,
    UINT64 *ElapsedPeriods
);

#endif
