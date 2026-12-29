/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/IoLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include "AppleAicMmio.h"
#include "AppleAicHardware.h"
#include "AppleAicRegisters.h"

#define TEST_PAGES 5
#define TEST_SIZE  0x5000

#define CHECK(Expression)                 \
    do {                                  \
        if (!(Expression)) {              \
            Print(L"[FAIL] Line %u\n",     \
                  (UINT32)__LINE__);       \
            Status = EFI_DEVICE_ERROR;    \
            goto Done;                    \
        }                                 \
    } while (0)

EFI_STATUS EFIAPI UefiMain(
    EFI_HANDLE ImageHandle,
    EFI_SYSTEM_TABLE *SystemTable
)
{
    EFI_PHYSICAL_ADDRESS Base = 0;
    EFI_STATUS Status;
    AIC_MMIO Mmio = {0};
    AIC_HARDWARE Hardware = {0};
    UINT32 I;

    Print(L"AverageUEFI AIC MMIO backend probe\n\n");

    Status = gBS->AllocatePages(
        AllocateAnyPages,
        EfiBootServicesData,
        TEST_PAGES,
        &Base
    );

    if (EFI_ERROR(Status)) {
        return Status;
    }

    ZeroMem((VOID *)(UINTN)Base, TEST_SIZE);

    CHECK(!AicMmioInitialize(
        &Mmio, Base + 1, TEST_SIZE));

    CHECK(!AicMmioInitialize(
        &Mmio, Base, 0x1000));

    Print(L"[OK] Invalid MMIO regions rejected\n");

    CHECK(AicMmioInitialize(
        &Mmio, Base, TEST_SIZE));

    Print(L"[OK] MMIO transport initialized\n");

    AicMmioWrite(&Mmio, AIC_INFO, 512);
    AicMmioWrite(&Mmio, AIC_WHOAMI, 2);

    CHECK(AicMmioRead(&Mmio, AIC_INFO) == 512);
    CHECK(AicMmioRead(&Mmio, AIC_WHOAMI) == 2);

    CHECK(MmioRead32(
        (UINTN)Base + AIC_INFO) == 512);

    Print(L"[OK] Register reads and writes verified\n");

    CHECK(AicHardwareDiscover(
        &Hardware,
        AicMmioRead,
        AicMmioWrite,
        &Mmio
    ));

    CHECK(Hardware.IrqCount == 512);
    CHECK(Hardware.CpuTarget == 4);

    Print(L"[OK] Hardware discovery through MMIO\n");

    CHECK(AicHardwarePrepare(&Hardware));

    for (I = 0; I < 16; I++) {
        CHECK(AicMmioRead(
            &Mmio,
            AIC_MASK_SET + I * 4
        ) == 0xFFFFFFFFU);
    }

    Print(L"[OK] Interrupt mask writes verified\n");

    for (I = 0; I < 512; I++) {
        CHECK(AicMmioRead(
            &Mmio,
            AIC_TARGET + I * 4
        ) == 4);
    }

    Print(L"[OK] CPU routing writes verified\n");

    AicMmioWrite(
        &Mmio, AIC_EVENT, 0x000100DA);

    CHECK(AicHardwareReadEvent(
        &Hardware) == 0x000100DA);

    Print(L"[OK] Event register read verified\n");

    CHECK(!Mmio.Fault);

    AicMmioWrite(&Mmio, TEST_SIZE - 4, 0x12345678);

    CHECK(AicMmioRead(
        &Mmio, TEST_SIZE - 4
    ) == 0x12345678);

    Print(L"[OK] Final valid register accessible\n");

    AicMmioWrite(&Mmio, TEST_SIZE, 0xFFFFFFFF);

    CHECK(Mmio.Fault);

    Print(L"[OK] Out-of-bounds write blocked\n");

    Mmio.Fault = FALSE;

    CHECK(AicMmioRead(&Mmio, 1) == 0);
    CHECK(Mmio.Fault);

    Print(L"[OK] Unaligned register read blocked\n");

    Mmio.Fault = FALSE;

    CHECK(AicMmioRead(&Mmio, TEST_SIZE) == 0);
    CHECK(Mmio.Fault);

    Print(L"[OK] Out-of-bounds read blocked\n");

    Status = EFI_SUCCESS;

    Print(L"\nAll AIC MMIO backend tests passed!\n");

Done:
    gBS->FreePages(Base, TEST_PAGES);

    return Status;
}
