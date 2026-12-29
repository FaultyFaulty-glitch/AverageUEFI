/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>

#include "AppleTimerProtocol.h"

STATIC UINT64 mNow;
STATIC UINT64 mCompare;
STATIC UINT64 mDuration;
STATIC UINT32 mCalls;
STATIC BOOLEAN mEnabled;

#define CHECK(Expression)                 \
    do {                                  \
        if (!(Expression)) {              \
            Print(L"[FAIL] Line %u\n",     \
                  (UINT32)__LINE__);       \
            return EFI_DEVICE_ERROR;      \
        }                                 \
    } while (0)

STATIC UINT64 MockRead(VOID *Context)
{
    (VOID)Context;
    return mNow;
}

STATIC VOID MockArm(
    VOID *Context,
    UINT64 Deadline
)
{
    (VOID)Context;
    mCompare = Deadline;
    mEnabled = TRUE;
}

STATIC VOID MockStop(VOID *Context)
{
    (VOID)Context;
    mEnabled = FALSE;
}

STATIC VOID EFIAPI Notify(UINT64 Duration)
{
    mCalls++;
    mDuration = Duration;
}

EFI_STATUS EFIAPI
UefiMain(
    EFI_HANDLE ImageHandle,
    EFI_SYSTEM_TABLE *SystemTable
)
{
    APPLE_TIMER_BACKEND Backend = {
        MockRead,
        MockArm,
        MockStop,
        NULL
    };

    EFI_TIMER_ARCH_PROTOCOL *P;
    UINT64 Period;

    Print(L"AverageUEFI Apple timer protocol probe\n\n");

    P = &gAppleTimerProtocol;

    CHECK(AppleTimerProtocolInitialize(
        62500000, &Backend));

    CHECK(!mEnabled);

    Print(L"[OK] Timer initialized and disabled\n");

    CHECK(P->RegisterHandler(P, Notify)
          == EFI_SUCCESS);

    CHECK(P->RegisterHandler(P, Notify)
          == EFI_ALREADY_STARTED);

    Print(L"[OK] Notification handler registered\n");

    mNow = 1000000;

    CHECK(P->SetTimerPeriod(P, 100000)
          == EFI_SUCCESS);

    CHECK(mEnabled);
    CHECK(mCompare == 1625000);

    CHECK(P->GetTimerPeriod(P, &Period)
          == EFI_SUCCESS);

    CHECK(Period == 100000);

    Print(L"[OK] 10 ms timer configured\n");

    mNow = 1624999;

    CHECK(!AppleTimerProtocolDispatch());
    CHECK(mCalls == 0);

    Print(L"[OK] Premature expiration rejected\n");

    mNow = 1625000;

    CHECK(AppleTimerProtocolDispatch());

    CHECK(mCalls == 1);
    CHECK(mDuration == 100000);
    CHECK(mCompare == 2250000);

    Print(L"[OK] Timer notification delivered\n");
    Print(L"[OK] Next deadline programmed\n");

    mNow = 3500100;

    CHECK(AppleTimerProtocolDispatch());

    CHECK(mCalls == 2);
    CHECK(mDuration == 300000);
    CHECK(mCompare == 4125000);

    Print(L"[OK] Missed periods recovered\n");
    Print(L"[OK] Original schedule preserved\n");

    CHECK(P->SetTimerPeriod(P, MAX_UINT64)
          == EFI_UNSUPPORTED);

    CHECK(mCompare == 4125000);
    CHECK(mEnabled);

    Print(L"[OK] Invalid period preserves timer\n");

    CHECK(P->SetTimerPeriod(P, 0)
          == EFI_SUCCESS);

    CHECK(!mEnabled);
    CHECK(!AppleTimerProtocolDispatch());

    CHECK(P->GetTimerPeriod(P, &Period)
          == EFI_SUCCESS);

    CHECK(Period == 0);

    Print(L"[OK] Timer successfully disabled\n");

    CHECK(P->RegisterHandler(P, NULL)
          == EFI_SUCCESS);

    CHECK(P->RegisterHandler(P, NULL)
          == EFI_INVALID_PARAMETER);

    Print(L"[OK] Notification handler unregistered\n");

    // Verify fractional tick accounting at 24 MHz.
    CHECK(AppleTimerProtocolInitialize(
        24000000, &Backend));

    CHECK(P->RegisterHandler(P, Notify)
          == EFI_SUCCESS);

    mCalls = 0;
    mNow = 0;

    CHECK(P->SetTimerPeriod(P, 1)
          == EFI_SUCCESS);

    CHECK(mCompare == 3);

    CHECK(P->GetTimerPeriod(P, &Period)
          == EFI_SUCCESS);

    CHECK(Period == 2);

    mNow = 3;
    CHECK(AppleTimerProtocolDispatch());
    CHECK(mDuration == 1);

    mNow = 6;
    CHECK(AppleTimerProtocolDispatch());
    CHECK(mDuration == 1);

    mNow = 9;
    CHECK(AppleTimerProtocolDispatch());
    CHECK(mDuration == 1);

    mNow = 12;
    CHECK(AppleTimerProtocolDispatch());
    CHECK(mDuration == 2);

    CHECK(mCalls == 4);

    Print(L"[OK] Fractional time preserved\n");

    CHECK(P->SetTimerPeriod(P, 0)
          == EFI_SUCCESS);

    CHECK(P->RegisterHandler(P, NULL)
          == EFI_SUCCESS);

    CHECK(P->GenerateSoftInterrupt(P)
          == EFI_UNSUPPORTED);

    Print(L"[OK] Soft interrupt status verified\n");

    Print(L"\nAll Apple timer protocol tests passed!\n");

    return EFI_SUCCESS;
}
