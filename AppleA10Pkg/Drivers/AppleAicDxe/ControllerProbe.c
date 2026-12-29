/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>

#include "AppleAicController.h"
#include "AppleAicRegisters.h"

#define TEST_COUNT 512
#define TEST_IRQ 218
#define TEST_EVENT 0x000100DA

STATIC UINT32 mMasks[TEST_COUNT / 32];
STATIC UINT32 mTargets[TEST_COUNT];

STATIC UINT32 mEvent;
STATIC UINT32 mEventReads;
STATIC UINT32 mCalls;
STATIC UINTN mLastSource;

STATIC BOOLEAN mBadIo;
STATIC BOOLEAN mComplete;
STATIC EFI_STATUS mEoiStatus;

#define CHECK(Expression)                 \
    do {                                  \
        if (!(Expression)) {              \
            Print(L"[FAIL] Line %u\n",     \
                  (UINT32)__LINE__);       \
            return EFI_DEVICE_ERROR;      \
        }                                 \
    } while (0)

STATIC UINT32 MockRead(
    VOID *Context,
    UINT32 Offset
)
{
    UINT32 Event;

    (VOID)Context;

    switch (Offset) {
    case AIC_INFO:
        return TEST_COUNT;

    case AIC_WHOAMI:
        return 2;

    case AIC_EVENT:
        mEventReads++;

        Event = mEvent;
        mEvent = 0;

        // Simulate automatic masking on event read.
        if (Event == TEST_EVENT) {
            mMasks[TEST_IRQ / 32] |=
                AIC_MASK_BIT(TEST_IRQ);
        }

        return Event;

    default:
        mBadIo = TRUE;
        return 0;
    }
}

STATIC VOID MockWrite(
    VOID *Context,
    UINT32 Offset,
    UINT32 Value
)
{
    UINT32 Index;

    (VOID)Context;

    if (Offset & 3) {
        mBadIo = TRUE;
        return;
    }

    if (Offset >= AIC_MASK_SET &&
        Offset < AIC_MASK_SET + sizeof(mMasks)) {

        Index = (Offset - AIC_MASK_SET) / 4;
        mMasks[Index] |= Value;

    } else if (
        Offset >= AIC_MASK_CLR &&
        Offset < AIC_MASK_CLR + sizeof(mMasks)) {

        Index = (Offset - AIC_MASK_CLR) / 4;
        mMasks[Index] &= ~Value;

    } else if (
        Offset >= AIC_TARGET &&
        Offset < AIC_TARGET + sizeof(mTargets)) {

        Index = (Offset - AIC_TARGET) / 4;
        mTargets[Index] = Value;

    } else {
        mBadIo = TRUE;
    }
}

STATIC BOOLEAN IsMasked(UINT32 Source)
{
    return (mMasks[Source / 32] &
            AIC_MASK_BIT(Source)) != 0;
}

STATIC VOID EFIAPI TestHandler(
    HARDWARE_INTERRUPT_SOURCE Source,
    EFI_SYSTEM_CONTEXT SystemContext
)
{
    (VOID)SystemContext;

    mCalls++;
    mLastSource = Source;

    if (mComplete) {
        mEoiStatus =
            gAppleAicProtocol.EndOfInterrupt(
                &gAppleAicProtocol,
                Source
            );
    }
}

EFI_STATUS EFIAPI UefiMain(
    EFI_HANDLE ImageHandle,
    EFI_SYSTEM_TABLE *SystemTable
)
{
    EFI_HARDWARE_INTERRUPT_PROTOCOL *P;
    EFI_SYSTEM_CONTEXT CpuContext = {0};
    UINT32 I;

    Print(L"AverageUEFI unified AIC controller probe\n\n");

    P = &gAppleAicProtocol;

    CHECK(!AppleAicControllerDispatch(CpuContext));

    CHECK(AppleAicControllerInitialize(
        MockRead, MockWrite, NULL));

    for (I = 0; I < TEST_COUNT; I++) {
        CHECK(IsMasked(I));
        CHECK(mTargets[I] == 4);
    }

    Print(L"[OK] Hardware discovered and initialized\n");
    Print(L"[OK] Interrupts routed to boot CPU\n");

    CHECK(!AppleAicControllerInitialize(
        MockRead, MockWrite, NULL));

    Print(L"[OK] Duplicate initialization rejected\n");

    CHECK(P->RegisterInterruptSource(
        P, TEST_IRQ, TestHandler
    ) == EFI_SUCCESS);

    CHECK(!IsMasked(TEST_IRQ));

    Print(L"[OK] UEFI interrupt handler registered\n");

    mEvent = TEST_EVENT;

    CHECK(AppleAicControllerDispatch(CpuContext));
    CHECK(mEventReads == 1);
    CHECK(mCalls == 1);
    CHECK(mLastSource == TEST_IRQ);
    CHECK(IsMasked(TEST_IRQ));

    Print(L"[OK] Hardware event reached UEFI handler\n");
    Print(L"[OK] Event read exactly once\n");
    Print(L"[OK] Interrupt masked during service\n");

    CHECK(P->EndOfInterrupt(
        P, TEST_IRQ
    ) == EFI_SUCCESS);

    CHECK(!IsMasked(TEST_IRQ));

    Print(L"[OK] Explicit EOI rearmed interrupt\n");

    CHECK(!AppleAicControllerDispatch(CpuContext));
    CHECK(mCalls == 1);

    Print(L"[OK] Empty event did not invoke handler\n");

    // Complete the next interrupt inside its handler.
    mComplete = TRUE;
    mEvent = TEST_EVENT;

    CHECK(AppleAicControllerDispatch(CpuContext));
    CHECK(mCalls == 2);
    CHECK(mEoiStatus == EFI_SUCCESS);
    CHECK(!IsMasked(TEST_IRQ));

    Print(L"[OK] Handler-side EOI successful\n");

    // Test a stale event on a disabled source.
    CHECK(P->DisableInterruptSource(
        P, TEST_IRQ
    ) == EFI_SUCCESS);

    mEvent = TEST_EVENT;

    CHECK(!AppleAicControllerDispatch(CpuContext));
    CHECK(mCalls == 2);
    CHECK(IsMasked(TEST_IRQ));

    Print(L"[OK] Disabled interrupt rejected\n");

    CHECK(P->RegisterInterruptSource(
        P, TEST_IRQ, NULL
    ) == EFI_SUCCESS);

    CHECK(!mBadIo);

    Print(L"[OK] All register accesses valid\n");

    Print(L"\nAll unified AIC controller tests passed!\n");

    return EFI_SUCCESS;
}
