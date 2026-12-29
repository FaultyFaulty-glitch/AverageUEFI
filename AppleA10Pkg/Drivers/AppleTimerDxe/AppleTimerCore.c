/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleTimerCore.h"

#define UNITS_PER_SECOND 10000000ULL
#define MAX_INTERVAL 0x7FFFFFFFFFFFFFFFULL

BOOLEAN AppleTimerPeriodToTicks(
    UINT64 Period,
    UINT32 Frequency,
    UINT64 *Ticks
)
{
    UINT64 Seconds;
    UINT64 Remainder;
    UINT64 Whole;
    UINT64 Fraction;

    if (!Ticks || !Frequency || !Period) {
        return FALSE;
    }

    Seconds = Period / UNITS_PER_SECOND;
    Remainder = Period % UNITS_PER_SECOND;

    if (Seconds > MAX_INTERVAL / Frequency) {
        return FALSE;
    }

    Whole = Seconds * Frequency;

    // Round up to the nearest timer tick.
    Fraction =
        (Remainder * Frequency +
         UNITS_PER_SECOND - 1)
        / UNITS_PER_SECOND;

    if (Fraction > MAX_INTERVAL - Whole) {
        return FALSE;
    }

    *Ticks = Whole + Fraction;

    return *Ticks != 0;
}

BOOLEAN AppleTimerAdvance(
    UINT64 Now,
    UINT64 Deadline,
    UINT64 Interval,
    UINT64 *NextDeadline,
    UINT64 *ElapsedPeriods
)
{
    UINT64 Late;

    if (!NextDeadline ||
        !ElapsedPeriods ||
        !Interval ||
        Interval > MAX_INTERVAL) {
        return FALSE;
    }

    Late = Now - Deadline;

    // Deadline has not been reached.
    if (Late > MAX_INTERVAL) {
        return FALSE;
    }

    *ElapsedPeriods = Late / Interval + 1;

    // Preserve the original timer schedule.
    *NextDeadline =
        Now + (Interval - Late % Interval);

    return TRUE;
}
