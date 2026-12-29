/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>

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


#define PHYSICAL_TIMER_IRQ 30

#define READ_REG(Reg, Value) \
    __asm__ volatile ("mrs %0, " #Reg \
        : "=r" (Value) :: "memory")

#define WRITE_REG(Reg, Value) \
    __asm__ volatile ("msr " #Reg ", %0\nisb" \
        :: "r" ((UINT64)(Value)) : "memory")

STATIC EFI_HARDWARE_INTERRUPT_PROTOCOL *mGic;
STATIC volatile BOOLEAN mDone;
STATIC BOOLEAN mDispatched;
STATIC EFI_STATUS mGicEoi;

STATIC VOID EFIAPI LiveIrqHandler(
    HARDWARE_INTERRUPT_SOURCE Source,
    EFI_SYSTEM_CONTEXT SystemContext
)
{
    // Stop the physical timer before acknowledging.
    WRITE_REG(cntp_ctl_el0, 0);

    // Inject a simulated Apple AIC event.
    mEvent = TEST_EVENT;

    mDispatched =
        AppleAicControllerDispatch(SystemContext);

    mGicEoi = mGic->EndOfInterrupt(
        mGic, Source
    );

    mDone = TRUE;
}

EFI_STATUS EFIAPI UefiMain(
    EFI_HANDLE ImageHandle,
    EFI_SYSTEM_TABLE *SystemTable
)
{
    EFI_STATUS Status;
    EFI_TPL OldTpl;
    BOOLEAN Enabled;

    UINT64 CurrentEl;
    UINT64 SavedControl;
    UINT64 SavedCompare;
    UINT64 Frequency;
    UINT64 Start;
    UINT64 Now;

    Print(L"AverageUEFI live AIC IRQ probe\n\n");

    READ_REG(CurrentEL, CurrentEl);

    if (CurrentEl != 4) {
        return EFI_UNSUPPORTED;
    }

    Status = gBS->LocateProtocol(
        &gHardwareInterruptProtocolGuid,
        NULL,
        (VOID **)&mGic
    );

    if (EFI_ERROR(Status)) {
        return Status;
    }

    CHECK(AppleAicControllerInitialize(
        MockRead, MockWrite, NULL));

    CHECK(gAppleAicProtocol.RegisterInterruptSource(
        &gAppleAicProtocol,
        TEST_IRQ,
        TestHandler
    ) == EFI_SUCCESS);

    mComplete = TRUE;

    OldTpl = gBS->RaiseTPL(TPL_HIGH_LEVEL);

    READ_REG(cntp_ctl_el0, SavedControl);
    READ_REG(cntp_cval_el0, SavedCompare);
    READ_REG(cntfrq_el0, Frequency);

    Status = mGic->GetInterruptSourceState(
        mGic, PHYSICAL_TIMER_IRQ, &Enabled
    );

    if (EFI_ERROR(Status) ||
        Enabled ||
        (SavedControl & 1) ||
        Frequency < 100) {

        gBS->RestoreTPL(OldTpl);

        Print(L"[FAIL] Physical timer unavailable\n");

        return EFI_UNSUPPORTED;
    }

    Status = mGic->RegisterInterruptSource(
        mGic,
        PHYSICAL_TIMER_IRQ,
        LiveIrqHandler
    );

    if (EFI_ERROR(Status)) {
        gBS->RestoreTPL(OldTpl);
        return Status;
    }

    mDone = FALSE;

    READ_REG(cntpct_el0, Start);

    WRITE_REG(cntp_tval_el0, Frequency / 100);
    WRITE_REG(cntp_ctl_el0, 1);

    gBS->RestoreTPL(OldTpl);

    // Wait up to one second for a real interrupt.
    do {
        READ_REG(cntpct_el0, Now);
    } while (!mDone && Now - Start < Frequency);

    OldTpl = gBS->RaiseTPL(TPL_HIGH_LEVEL);

    WRITE_REG(cntp_ctl_el0, 0);

    Status = mGic->RegisterInterruptSource(
        mGic,
        PHYSICAL_TIMER_IRQ,
        NULL
    );

    if (EFI_ERROR(Status)) {
        // Never unload with a registered callback.
        while (TRUE) {
            __asm__ volatile ("nop");
        }
    }

    WRITE_REG(cntp_cval_el0, SavedCompare);
    WRITE_REG(cntp_ctl_el0, SavedControl & 3);

    gBS->RestoreTPL(OldTpl);

    CHECK(mDone);
    Print(L"[OK] Genuine CPU IRQ received\n");

    CHECK(mDispatched);
    CHECK(mEventReads == 1);

    Print(L"[OK] IRQ reached AIC controller\n");

    CHECK(mCalls == 1);
    CHECK(mLastSource == TEST_IRQ);

    Print(L"[OK] AIC handler executed\n");

    CHECK(mEoiStatus == EFI_SUCCESS);
    CHECK(!IsMasked(TEST_IRQ));

    Print(L"[OK] AIC interrupt completed\n");

    CHECK(mGicEoi == EFI_SUCCESS);

    Print(L"[OK] Physical interrupt completed\n");

    CHECK(!mBadIo);

    Print(L"[OK] Original timer configuration restored\n");

    CHECK(gAppleAicProtocol.RegisterInterruptSource(
        &gAppleAicProtocol,
        TEST_IRQ,
        NULL
    ) == EFI_SUCCESS);

    Print(L"\nLive AIC IRQ test passed!\n");

    return EFI_SUCCESS;
}
