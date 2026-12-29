/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Protocol/FdtClient.h>
#include <Library/UefiBootServicesTableLib.h>

#include "AppleAicFdt.h"

STATIC UINT64 ReadBe64(CONST UINT8 *Data)
{
    UINT64 Value = 0;
    UINT32 I;

    for (I = 0; I < 8; I++) {
        Value = (Value << 8) | Data[I];
    }

    return Value;
}

EFI_STATUS AppleAicDiscoverFdt(
    APPLE_AIC_REGION *Region
)
{
    FDT_CLIENT_PROTOCOL *Fdt;
    EFI_STATUS Status;

    CONST VOID *Reg;
    UINTN AddressCells;
    UINTN SizeCells;
    UINT32 RegSize;

    UINT64 Base;
    UINT64 Size;

    if (!Region) {
        return EFI_INVALID_PARAMETER;
    }

    Region->Base = 0;
    Region->Size = 0;

    Status = gBS->LocateProtocol(
        &gFdtClientProtocolGuid,
        NULL,
        (VOID **)&Fdt
    );

    if (EFI_ERROR(Status)) {
        return Status;
    }

    Status = Fdt->FindCompatibleNodeReg(
        Fdt,
        "apple,t8010-aic",
        &Reg,
        &AddressCells,
        &SizeCells,
        &RegSize
    );

    if (EFI_ERROR(Status)) {
        return Status;
    }

    if (!Reg ||
        AddressCells != 2 ||
        SizeCells != 2 ||
        RegSize != 16) {
        return EFI_UNSUPPORTED;
    }

    Base = ReadBe64((CONST UINT8 *)Reg);
    Size = ReadBe64((CONST UINT8 *)Reg + 8);

    if (!Base ||
        (Base & 0xFFF) ||
        (Size & 0xFFF) ||
        Size < 0x5000 ||
        Base > MAX_UINT64 - Size) {
        return EFI_COMPROMISED_DATA;
    }

    Region->Base = Base;
    Region->Size = Size;

    return EFI_SUCCESS;
}
