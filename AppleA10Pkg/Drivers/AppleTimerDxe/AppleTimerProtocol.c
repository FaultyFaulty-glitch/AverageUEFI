/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "AppleTimerCore.h"
#include "AppleTimerProtocol.h"

#define TIME_UNITS 10000000ULL

STATIC APPLE_TIMER_BACKEND mBackend;
STATIC EFI_TIMER_NOTIFY mNotify;

STATIC UINT32 mFrequency;
STATIC UINT64 mPeriod;
STATIC UINT64 mInterval;
STATIC UINT64 mDeadline;
STATIC UINT64 mFraction;
STATIC BOOLEAN mInitialized;

// Convert counter ticks into 100 ns units.
STATIC BOOLEAN
TicksToTime(
    UINT64 Ticks,
    UINT64 Carry,
    UINT64 *Time,
    UINT64 *Remainder
)
{
    UINT64 Seconds;
    UINT64 Fraction;
    UINT64 Whole;

    Seconds = Ticks / mFrequency;

    if (Seconds > MAX_UINT64 / TIME_UNITS) {
        return FALSE;
    }

    Whole = Seconds * TIME_UNITS;

    Fraction =
        (Ticks % mFrequency) * TIME_UNITS + Carry;

    if (Fraction / mFrequency > MAX_UINT64 - Whole) {
        return FALSE;
    }

    *Time = Whole + Fraction / mFrequency;
    *Remainder = Fraction % mFrequency;

    return TRUE;
}

STATIC EFI_STATUS EFIAPI
RegisterHandler(
    EFI_TIMER_ARCH_PROTOCOL *This,
    EFI_TIMER_NOTIFY Notify
)
{
    (VOID)This;

    if (!mInitialized) {
        return EFI_NOT_READY;
    }

    if (Notify && mNotify) {
        return EFI_ALREADY_STARTED;
    }

    if (!Notify && !mNotify) {
        return EFI_INVALID_PARAMETER;
    }

    mNotify = Notify;

    return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
SetTimerPeriod(
    EFI_TIMER_ARCH_PROTOCOL *This,
    UINT64 Period
)
{
    UINT64 Interval;
    UINT64 ActualPeriod;
    UINT64 Remainder;

    (VOID)This;

    if (!mInitialized) {
        return EFI_NOT_READY;
    }

    if (Period == 0) {
        mBackend.Stop(mBackend.Context);

        mPeriod = 0;
        mInterval = 0;
        mFraction = 0;

        return EFI_SUCCESS;
    }

    if (!AppleTimerPeriodToTicks(
            Period, mFrequency, &Interval)) {
        return EFI_UNSUPPORTED;
    }

    if (!TicksToTime(
            Interval, 0,
            &ActualPeriod, &Remainder)) {
        return EFI_UNSUPPORTED;
    }

    if (Remainder != 0) {
        if (ActualPeriod == MAX_UINT64) {
            return EFI_UNSUPPORTED;
        }
        ActualPeriod++;
    }

    mBackend.Stop(mBackend.Context);

    mPeriod = ActualPeriod;
    mInterval = Interval;
    mFraction = 0;

    mDeadline =
        mBackend.Read(mBackend.Context) + mInterval;

    mBackend.Arm(mBackend.Context, mDeadline);

    return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
GetTimerPeriod(
    EFI_TIMER_ARCH_PROTOCOL *This,
    UINT64 *Period
)
{
    (VOID)This;

    if (!Period) {
        return EFI_INVALID_PARAMETER;
    }

    if (!mInitialized) {
        return EFI_NOT_READY;
    }

    *Period = mPeriod;

    return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
GenerateSoftInterrupt(
    EFI_TIMER_ARCH_PROTOCOL *This
)
{
    (VOID)This;
    return EFI_UNSUPPORTED;
}

EFI_TIMER_ARCH_PROTOCOL gAppleTimerProtocol = {
    RegisterHandler,
    SetTimerPeriod,
    GetTimerPeriod,
    GenerateSoftInterrupt
};

BOOLEAN AppleTimerProtocolInitialize(
    UINT32 Frequency,
    CONST APPLE_TIMER_BACKEND *Backend
)
{
    if (!Frequency ||
        !Backend ||
        !Backend->Read ||
        !Backend->Arm ||
        !Backend->Stop) {
        return FALSE;
    }

    if (mInitialized && mInterval) {
        return FALSE;
    }

    mBackend = *Backend;
    mFrequency = Frequency;

    mPeriod = 0;
    mInterval = 0;
    mDeadline = 0;
    mFraction = 0;
    mNotify = NULL;

    mBackend.Stop(mBackend.Context);

    mInitialized = TRUE;

    return TRUE;
}

BOOLEAN AppleTimerProtocolDispatch(VOID)
{
    UINT64 Now;
    UINT64 Next;
    UINT64 Elapsed;
    UINT64 Duration;
    UINT64 Remainder;

    if (!mInitialized || !mInterval) {
        return FALSE;
    }

    Now = mBackend.Read(mBackend.Context);

    if (!AppleTimerAdvance(
            Now,
            mDeadline,
            mInterval,
            &Next,
            &Elapsed)) {
        return FALSE;
    }

    if (!TicksToTime(
            Elapsed * mInterval,
            mFraction,
            &Duration,
            &Remainder)) {
        Duration = MAX_UINT64;
        Remainder = 0;
    }

    mFraction = Remainder;
    mDeadline = Next;

    // Rearm before notifying the consumer.
    mBackend.Arm(mBackend.Context, mDeadline);

    if (mNotify) {
        mNotify(Duration);
    }

    return TRUE;
}
