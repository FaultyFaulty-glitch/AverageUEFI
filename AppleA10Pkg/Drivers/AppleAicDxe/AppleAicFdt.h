/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_FDT_H
#define APPLE_AIC_FDT_H

#include <Uefi.h>

typedef struct {
    EFI_PHYSICAL_ADDRESS Base;
    UINT64 Size;
} APPLE_AIC_REGION;

EFI_STATUS AppleAicDiscoverFdt(
    APPLE_AIC_REGION *Region
);

#endif
