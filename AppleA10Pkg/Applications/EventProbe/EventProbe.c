/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define PERIOD_100MS 1000000ULL

STATIC EFI_STATUS
PollEvent (
  EFI_EVENT Event,
  UINT64 TimeoutNs,
  UINT64 *ElapsedNs
  )
{
  UINT64 Start;
  EFI_STATUS Status;

  Start = GetPerformanceCounter ();

  do {
    Status = gBS->CheckEvent (Event);

    *ElapsedNs = GetTimeInNanoSecond (
      GetPerformanceCounter () - Start
      );

    if (Status != EFI_NOT_READY) {
      return Status;
    }

    gBS->Stall (1000);

  } while (*ElapsedNs < TimeoutNs);

  return EFI_TIMEOUT;
}

#define CHECK(Expression)                 \
  do {                                    \
    if (!(Expression)) {                  \
      Print (L"[FAIL] Line %u\n",          \
             (UINT32)__LINE__);            \
      Status = EFI_DEVICE_ERROR;          \
      goto Done;                          \
    }                                     \
  } while (0)

EFI_STATUS EFIAPI
UefiMain (
  EFI_HANDLE ImageHandle,
  EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_EVENT Event = NULL;
  EFI_STATUS Status;
  UINT64 Elapsed;
  UINT32 I;

  Print (L"AverageUEFI system timer probe\n\n");

  CHECK (gBS->CreateEvent (
    EVT_TIMER,
    TPL_APPLICATION,
    NULL,
    NULL,
    &Event
    ) == EFI_SUCCESS);

  Print (L"[OK] UEFI timer event created\n");

  // One-shot timer.

  CHECK (gBS->SetTimer (
    Event, TimerRelative, PERIOD_100MS
    ) == EFI_SUCCESS);

  CHECK (PollEvent (
    Event, 2000000000ULL, &Elapsed
    ) == EFI_SUCCESS);

  Print (L"[OK] One-shot timer fired after %lu ms\n",
         Elapsed / 1000000);

  CHECK (PollEvent (
    Event, 250000000ULL, &Elapsed
    ) == EFI_TIMEOUT);

  Print (L"[OK] One-shot timer did not repeat\n");

  // Periodic timer.

  CHECK (gBS->SetTimer (
    Event, TimerPeriodic, PERIOD_100MS
    ) == EFI_SUCCESS);

  for (I = 0; I < 5; I++) {
    CHECK (PollEvent (
      Event, 2000000000ULL, &Elapsed
      ) == EFI_SUCCESS);

    Print (L"[OK] Periodic event %u: %lu ms\n",
           I + 1, Elapsed / 1000000);
  }

  // Cancel the periodic timer.

  CHECK (gBS->SetTimer (
    Event, TimerCancel, 0
    ) == EFI_SUCCESS);

  // Consume any previously signalled event.
  gBS->CheckEvent (Event);

  CHECK (PollEvent (
    Event, 300000000ULL, &Elapsed
    ) == EFI_TIMEOUT);

  Print (L"[OK] Timer cancellation verified\n");

  Status = EFI_SUCCESS;

  Print (L"\nAll system timer tests passed!\n");

Done:
  if (Event != NULL) {
    gBS->SetTimer (Event, TimerCancel, 0);
    gBS->CloseEvent (Event);
  }

  return Status;
}
