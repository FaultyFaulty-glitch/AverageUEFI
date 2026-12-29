/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/UefiLib.h>

#include "AppleAicFdt.h"

EFI_STATUS EFIAPI UefiMain(
    EFI_HANDLE ImageHandle,
    EFI_SYSTEM_TABLE *SystemTable
)
{
    APPLE_AIC_REGION Region;
    EFI_STATUS Status;

    Print(L"AverageUEFI AIC device-tree probe\n\n");

    Status = AppleAicDiscoverFdt(&Region);

    if (EFI_ERROR(Status)) {
        Print(L"[FAIL] AIC discovery: %r\n", Status);
        return Status;
    }

    Print(L"[OK] Apple T8010 AIC node discovered\n");

    Print(L"MMIO base: 0x%lx\n", Region.Base);
    Print(L"MMIO size: 0x%lx\n", Region.Size);

    if (Region.Base != 0x20E100000ULL ||
        Region.Size != 0x100000ULL) {
        Print(L"[FAIL] Unexpected MMIO region\n");
        return EFI_DEVICE_ERROR;
    }

    Print(L"[OK] A10 MMIO region verified\n");
    Print(L"[OK] No physical MMIO accesses performed\n");

    Print(L"\nAIC device-tree test passed!\n");

    return EFI_SUCCESS;
}
