/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>
#include "AppleAicProtocol.h"
#include "AppleAicRegisters.h"

#define TEST_IRQ 218
#define TEST_COUNT 512
#define TEST_EVENT 0x000100DA

STATIC UINT32 mMasks[TEST_COUNT / 32];
STATIC UINT32 mCalls;
STATIC UINTN  mLastSource;
STATIC BOOLEAN mInvalidWrite;

#define CHECK(Expression)                 \
  do {                                    \
    if (!(Expression)) {                  \
      Print (L"[FAIL] Line %u\n",         \
             (UINT32)__LINE__);           \
      return EFI_DEVICE_ERROR;            \
    }                                     \
  } while (0)

STATIC VOID
MockWrite (
  VOID *Context,
  UINT32 Offset,
  UINT32 Value
  )
{
  UINT32 Index;

  (VOID)Context;

  if ((Offset & 3) != 0) {
    mInvalidWrite = TRUE;
    return;
  }

  if (Offset >= AIC_MASK_SET &&
      Offset < AIC_MASK_SET + sizeof (mMasks)) {

    Index = (Offset - AIC_MASK_SET) / 4;
    mMasks[Index] |= Value;

  } else if (
      Offset >= AIC_MASK_CLR &&
      Offset < AIC_MASK_CLR + sizeof (mMasks)) {

    Index = (Offset - AIC_MASK_CLR) / 4;
    mMasks[Index] &= ~Value;

  } else {
    mInvalidWrite = TRUE;
  }
}

STATIC BOOLEAN
IsMasked (
  UINT32 Source
  )
{
  return (mMasks[Source / 32] &
          AIC_MASK_BIT(Source)) != 0;
}

STATIC VOID EFIAPI
TestHandler (
  HARDWARE_INTERRUPT_SOURCE Source,
  EFI_SYSTEM_CONTEXT SystemContext
  )
{
  (VOID)SystemContext;
  mLastSource = Source;
  mCalls++;
}

EFI_STATUS EFIAPI
UefiMain (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_HARDWARE_INTERRUPT_PROTOCOL *P;
  EFI_SYSTEM_CONTEXT CpuContext = {0};
  BOOLEAN Enabled;
  UINT32 I;

  Print (L"AverageUEFI A10 AIC protocol probe\n\n");

  P = &gAppleAicProtocol;

  CHECK (AppleAicProtocolInitialize (
    TEST_COUNT, MockWrite, NULL
    ));

  for (I = 0; I < TEST_COUNT; I++) {
    CHECK (IsMasked (I));
  }

  Print (L"[OK] All interrupts initially masked\n");

  CHECK (P->RegisterInterruptSource (
    P, TEST_IRQ, TestHandler
    ) == EFI_SUCCESS);

  CHECK (!IsMasked (TEST_IRQ));

  Print (L"[OK] Handler registered and enabled\n");

  CHECK (P->RegisterInterruptSource (
    P, TEST_IRQ, TestHandler
    ) == EFI_ALREADY_STARTED);

  Print (L"[OK] Duplicate registration rejected\n");

  CHECK (P->GetInterruptSourceState (
    P, TEST_IRQ, &Enabled
    ) == EFI_SUCCESS);

  CHECK (Enabled);

  Print (L"[OK] Interrupt state retrieved\n");

  // Simulate automatic masking by the AIC event read.
  mMasks[TEST_IRQ / 32] |= AIC_MASK_BIT(TEST_IRQ);

  CHECK (AppleAicProtocolDispatch (
    TEST_EVENT, CpuContext
    ));

  CHECK (mCalls == 1);
  CHECK (mLastSource == TEST_IRQ);
  CHECK (IsMasked (TEST_IRQ));

  Print (L"[OK] IRQ dispatched to UEFI handler\n");
  Print (L"[OK] IRQ masked until explicit EOI\n");

  CHECK (P->EndOfInterrupt (
    P, TEST_IRQ
    ) == EFI_SUCCESS);

  CHECK (!IsMasked (TEST_IRQ));

  Print (L"[OK] EOI unmasked the interrupt\n");

  CHECK (P->EndOfInterrupt (
    P, TEST_IRQ
    ) == EFI_NOT_READY);

  Print (L"[OK] Duplicate EOI rejected\n");

  CHECK (P->DisableInterruptSource (
    P, TEST_IRQ
    ) == EFI_SUCCESS);

  CHECK (IsMasked (TEST_IRQ));

  CHECK (P->GetInterruptSourceState (
    P, TEST_IRQ, &Enabled
    ) == EFI_SUCCESS);

  CHECK (!Enabled);

  Print (L"[OK] Interrupt disabled\n");

  CHECK (P->EnableInterruptSource (
    P, TEST_IRQ
    ) == EFI_SUCCESS);

  CHECK (!IsMasked (TEST_IRQ));

  Print (L"[OK] Interrupt re-enabled\n");

  CHECK (P->RegisterInterruptSource (
    P, TEST_IRQ, NULL
    ) == EFI_SUCCESS);

  CHECK (IsMasked (TEST_IRQ));

  Print (L"[OK] Handler unregistered\n");

  CHECK (!mInvalidWrite);

  Print (L"[OK] All register writes valid\n");
  Print (L"\nAll AIC protocol tests passed!\n");

  return EFI_SUCCESS;
}
