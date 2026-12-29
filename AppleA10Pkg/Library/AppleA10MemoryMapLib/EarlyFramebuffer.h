/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef EARLY_FRAMEBUFFER_H
#define EARLY_FRAMEBUFFER_H

#include <Uefi.h>
#include <Library/FdtLib.h>
#include <Library/BaseMemoryLib.h>
#include "../MemoryDiscoveryLib/MemoryDiscovery.h"

STATIC EFI_STATUS
DiscoverEarlyFramebuffer(
    CONST VOID *Fdt,
    MEMORY_REGION *Region
)
{
    INT32 Node;
    INT32 Parent;
    INT32 Child;
    INT32 Length;
    CONST UINT32 *Reg;
    CONST VOID *Prop;
    BOOLEAN Found = FALSE;

    Region->Base = 0;
    Region->Size = 0;

    if (FdtCheckHeader(Fdt) != 0) {
        return EFI_COMPROMISED_DATA;
    }

    Node = FdtNodeOffsetByCompatible(
        Fdt, -1, "apple,simple-framebuffer"
    );

    if (Node == -FDT_ERR_NOTFOUND) {
        return EFI_NOT_FOUND;
    }

    if (Node < 0) {
        return EFI_COMPROMISED_DATA;
    }

    // Reject ambiguous framebuffer descriptions.
    if (FdtNodeOffsetByCompatible(
            Fdt, Node,
            "apple,simple-framebuffer"
        ) != -FDT_ERR_NOTFOUND) {
        return EFI_UNSUPPORTED;
    }

    Parent = FdtPathOffset(Fdt, "/chosen");

    if (Parent < 0) {
        return EFI_UNSUPPORTED;
    }

    // Require a direct child of /chosen.
    FdtForEachSubnode(Child, Fdt, Parent) {
        if (Child == Node) {
            Found = TRUE;
            break;
        }
    }

    if (!Found ||
        FdtAddressCells(Fdt, Parent) != 2 ||
        FdtSizeCells(Fdt, Parent) != 2) {
        return EFI_UNSUPPORTED;
    }

    Prop = FdtGetProp(
        Fdt, Parent, "ranges", &Length);

    if ((Prop && Length != 0) ||
        (!Prop && Length != -FDT_ERR_NOTFOUND)) {
        return EFI_UNSUPPORTED;
    }

    Prop = FdtGetProp(
        Fdt, Node, "status", &Length);

    if (Prop) {
        if (!((Length == 5 &&
               CompareMem(Prop, "okay", 5) == 0) ||
              (Length == 3 &&
               CompareMem(Prop, "ok", 3) == 0))) {
            return EFI_UNSUPPORTED;
        }
    } else if (Length != -FDT_ERR_NOTFOUND) {
        return EFI_COMPROMISED_DATA;
    }

    // Memory-region overrides are not supported yet.
    Prop = FdtGetProp(
        Fdt, Node, "memory-region", &Length);

    if (Prop || Length != -FDT_ERR_NOTFOUND) {
        return EFI_UNSUPPORTED;
    }

    Reg = FdtGetProp(Fdt, Node, "reg", &Length);

    if (!Reg || Length != 16) {
        return EFI_COMPROMISED_DATA;
    }

    Region->Base =
        ((UINT64)Fdt32ToCpu(Reg[0]) << 32) |
        Fdt32ToCpu(Reg[1]);

    Region->Size =
        ((UINT64)Fdt32ToCpu(Reg[2]) << 32) |
        Fdt32ToCpu(Reg[3]);

    if (!Region->Base ||
        !Region->Size ||
        (Region->Base & 0xFFF) ||
        (Region->Size & 0xFFF) ||
        Region->Base > MAX_UINT64 - Region->Size) {
        return EFI_COMPROMISED_DATA;
    }

    return EFI_SUCCESS;
}

#endif
