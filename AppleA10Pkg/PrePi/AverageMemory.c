/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/FdtLib.h>
#include "MemoryDiscovery.h"

#define MAX_REGIONS 64

BOOLEAN
AverageFindMemnode (
  VOID   *Fdt,
  UINT64 *MemoryBase,
  UINT64 *MemorySize,
  UINT64 ImageBase,
  UINT64 ImageSize,
  UINT64 RequiredSize
  )
{
  MEMORY_REGION Ram;
  MEMORY_REGION Reserved[MAX_REGIONS];

  UINTN Count = 0;
  UINTN ActualCount;
  UINTN I;

  INTN Entries;
  INT32 Parent, Node, Length;
  CONST UINT32 *Reg;

  UINT64 Selected;
  UINT64 SafeEnd;

  if (FdtCheckHeader (Fdt) != 0) {
    return FALSE;
  }

  if (FdtAddressCells (Fdt, 0) != 2 ||
      FdtSizeCells (Fdt, 0) != 2) {
    return FALSE;
  }

  Node = FdtPathOffset (Fdt, "/memory");
  if (Node < 0) {
    return FALSE;
  }

  Reg = FdtGetProp (Fdt, Node, "reg", &Length);

  if (Reg == NULL || Length != 16) {
    return FALSE;
  }

  Ram.Base = ((UINT64)Fdt32ToCpu (Reg[0]) << 32)
             | Fdt32ToCpu (Reg[1]);

  Ram.Size = ((UINT64)Fdt32ToCpu (Reg[2]) << 32)
             | Fdt32ToCpu (Reg[3]);

  // Read the FDT reservation table.
  Entries = FdtGetNumberOfReserveMapEntries (Fdt);

  if (Entries < 0 || Entries > MAX_REGIONS - 2) {
    return FALSE;
  }

  for (I = 0; I < (UINTN)Entries; I++) {
    if (FdtGetReserveMapEntry (
          Fdt, I,
          &Reserved[Count].Base,
          &Reserved[Count].Size
          ) != 0) {
      return FALSE;
    }

    Count++;
  }

  // Read static /reserved-memory regions.
  Parent = FdtPathOffset (Fdt, "/reserved-memory");

  if (Parent >= 0) {
    if (FdtAddressCells (Fdt, Parent) != 2 ||
        FdtSizeCells (Fdt, Parent) != 2) {
      return FALSE;
    }

    FdtForEachSubnode (Node, Fdt, Parent) {
      Reg = FdtGetProp (Fdt, Node, "reg", &Length);

      if (Reg == NULL || Length <= 0 ||
          Length % 16 != 0) {
        return FALSE;
      }

      while (Length > 0) {
        if (Count >= MAX_REGIONS - 2) {
          return FALSE;
        }

        Reserved[Count].Base =
          ((UINT64)Fdt32ToCpu (Reg[0]) << 32)
          | Fdt32ToCpu (Reg[1]);

        Reserved[Count].Size =
          ((UINT64)Fdt32ToCpu (Reg[2]) << 32)
          | Fdt32ToCpu (Reg[3]);

        Count++;
        Reg += 4;
        Length -= 16;
      }
    }
  } else if (Parent != -FDT_ERR_NOTFOUND) {
    return FALSE;
  }

  ActualCount = Count;

  // Avoid the loaded firmware and original DTB.
  Reserved[Count++] = (MEMORY_REGION) {
    ImageBase, ImageSize
  };

  Reserved[Count++] = (MEMORY_REGION) {
    (UINT64)(UINTN)Fdt, FdtTotalSize (Fdt)
  };

  if (!SelectMemoryRegion (
         Ram, Reserved, Count,
         RequiredSize, 4096, &Selected
         )) {
    return FALSE;
  }

  SafeEnd = Selected + RequiredSize;

  // This initial implementation only supports a
  // conservative top-of-RAM reservation.
  // Reject reservations inside the exposed RAM.
  for (I = 0; I < ActualCount; I++) {
    if (Reserved[I].Base < SafeEnd &&
        Reserved[I].Base + Reserved[I].Size > Ram.Base) {
      return FALSE;
    }
  }

  // Ensure the firmware is below the selected region.
  if (ImageBase < Ram.Base ||
      ImageBase > Selected ||
      ImageSize > Selected - ImageBase) {
    return FALSE;
  }

  *MemoryBase = Ram.Base;
  *MemorySize = SafeEnd - Ram.Base;

  return TRUE;
}
