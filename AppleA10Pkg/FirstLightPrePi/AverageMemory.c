/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <Uefi.h>
#include <Library/FdtLib.h>
#include "MemoryDiscovery.h"
#include "EarlyFramebuffer.h"

#define MAX_REGIONS 64
// The FirstLight FDF reserves 96 KiB for header, DTB and temporary stack.
#define FIRSTLIGHT_MAX_DTB_SIZE 0x10000U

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
  UINT64 PrefixEnd;
  UINT64 ReservationEnd;
  UINT64 FdtBase;
  UINT32 FdtSize;
  MEMORY_REGION Framebuffer;
  EFI_STATUS FbStatus;
  BOOLEAN Covered;

  if (Fdt == NULL || MemoryBase == NULL || MemorySize == NULL ||
      FdtCheckHeader (Fdt) != 0) {
    return FALSE;
  }

  FdtSize = FdtTotalSize (Fdt);
  FdtBase = (UINT64)(UINTN)Fdt;

  // Keep the copied DTB disjoint from the temporary stack and FV.
  // The input buffer must be readable for the complete DTB.
  if (FdtSize < sizeof (FDT_HEADER) ||
      FdtSize > FIRSTLIGHT_MAX_DTB_SIZE ||
      FdtBase > MAX_UINT64 - FdtSize ||
      ImageSize == 0 || ImageBase > MAX_UINT64 - ImageSize ||
      (FdtBase < ImageBase + ImageSize &&
       ImageBase < FdtBase + FdtSize)) {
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

  if (Ram.Size == 0 || Ram.Base > MAX_UINT64 - Ram.Size ||
      (Ram.Base & 0xFFF) != 0) {
    return FALSE;
  }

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

  // Discover and protect the loader framebuffer.
  FbStatus = DiscoverEarlyFramebuffer (
    Fdt, &Framebuffer
    );

  if (FbStatus != EFI_NOT_FOUND) {
    if (EFI_ERROR (FbStatus)) {
      return FALSE;
    }

    // The framebuffer must reside inside physical RAM.
    if (!Ram.Size ||
        Ram.Base > MAX_UINT64 - Ram.Size ||
        Framebuffer.Base < Ram.Base ||
        Framebuffer.Base + Framebuffer.Size >
          Ram.Base + Ram.Size) {
      return FALSE;
    }

    if (ImageBase > MAX_UINT64 - ImageSize) {
      return FALSE;
    }

    // Do not allow overlap with the firmware image.
    if (Framebuffer.Base < ImageBase + ImageSize &&
        ImageBase < Framebuffer.Base + Framebuffer.Size) {
      return FALSE;
    }

    // Avoid overlap with the original DTB.
    if ((UINT64)(UINTN)Fdt >
          MAX_UINT64 - FdtTotalSize (Fdt)) {
      return FALSE;
    }

    if (Framebuffer.Base <
          (UINT64)(UINTN)Fdt + FdtTotalSize (Fdt) &&
        (UINT64)(UINTN)Fdt <
          Framebuffer.Base + Framebuffer.Size) {
      return FALSE;
    }

    // Avoid duplicating an existing reservation.
    Covered = FALSE;

    for (I = 0; I < Count; I++) {
      if (Reserved[I].Base <= Framebuffer.Base &&
          Reserved[I].Size >= Framebuffer.Size &&
          Framebuffer.Base - Reserved[I].Base <=
            Reserved[I].Size - Framebuffer.Size) {
        Covered = TRUE;
        break;
      }
    }

    if (!Covered) {
      if (Count >= MAX_REGIONS - 2) {
        return FALSE;
      }

      Reserved[Count++] = Framebuffer;
    }
  }

  ActualCount = Count;

  // The current resource HOB and MMU implementation exposes one
  // contiguous RAM range. If a reservation splits it, use only the
  // page-aligned prefix before the first reserved page. Do not expose
  // memory beyond the hole or create a cacheable alias of the framebuffer.
  PrefixEnd = Ram.Base + Ram.Size;
  for (I = 0; I < ActualCount; I++) {
    if (Reserved[I].Size == 0 ||
        Reserved[I].Base > MAX_UINT64 - Reserved[I].Size) {
      return FALSE;
    }

    ReservationEnd = Reserved[I].Base + Reserved[I].Size;
    if (Reserved[I].Base < PrefixEnd && ReservationEnd > Ram.Base) {
      if (Reserved[I].Base <= Ram.Base) {
        return FALSE;
      }
      PrefixEnd = Reserved[I].Base & ~0xFFFULL;
    }
  }

  PrefixEnd &= ~0xFFFULL;
  if (PrefixEnd <= Ram.Base) {
    return FALSE;
  }

  Ram.Size = PrefixEnd - Ram.Base;

  // Avoid the loaded firmware and original DTB.
  Reserved[Count++] = (MEMORY_REGION) {
    ImageBase, ImageSize
  };

  Reserved[Count++] = (MEMORY_REGION) {
    FdtBase, FdtSize
  };

  if (!SelectMemoryRegion (
         Ram, Reserved, Count,
         RequiredSize, 4096, &Selected
         )) {
    return FALSE;
  }

  SafeEnd = Selected + RequiredSize;

  // Defensive check: the contiguous exposed prefix must not
  // intersect any permanent reservation.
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
