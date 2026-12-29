/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef EARLY_VISUAL_H
#define EARLY_VISUAL_H

#include <Library/HobLib.h>
#include <Library/PcdLib.h>

#include "EarlyFramebuffer.h"
#include "../Drivers/FramebufferDxe/AppleFramebufferHandoff.h"

STATIC BOOLEAN
EarlyReadU32 (
  CONST VOID *Fdt,
  INT32 Node,
  CONST CHAR8 *Name,
  UINT32 *Value
  )
{
  CONST UINT32 *Prop;
  INT32 Length;

  Prop = FdtGetProp (Fdt, Node, Name, &Length);

  if (Prop == NULL || Length != 4) {
    return FALSE;
  }

  *Value = Fdt32ToCpu (*Prop);
  return TRUE;
}

STATIC EFI_STATUS
InitializeEarlyVisual (VOID)
{
  CONST VOID *Fdt;
  CONST VOID *Format;
  INT32 Node;
  INT32 Length;

  UINT32 Stride;
  UINT32 X, Y;
  UINT32 Height;
  UINT32 Color;

  UINT64 RamBase;
  UINT64 RamSize;

  MEMORY_REGION Fb;
  FRAMEBUFFER_BACKEND_INFO Info;
  EFI_STATUS Status;

  volatile UINT32 *Pixels;

  RamBase = PcdGet64 (PcdSystemMemoryBase);
  RamSize = PcdGet64 (PcdSystemMemorySize);

  // This diagnostic is only for the A10 profile.
  if (RamBase != 0x40000000ULL ||
      !RamSize ||
      RamBase > MAX_UINT64 - RamSize) {
    return EFI_UNSUPPORTED;
  }

  Fdt = (CONST VOID *)(UINTN)
    PcdGet64 (PcdDeviceTreeInitialBaseAddress);

  if (Fdt == NULL) {
    return EFI_NOT_FOUND;
  }

  Status = DiscoverEarlyFramebuffer (Fdt, &Fb);

  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Require framebuffer outside allocatable RAM.
  if (Fb.Base < RamBase + RamSize ||
      Fb.Size > MAX_UINTN) {
    return EFI_COMPROMISED_DATA;
  }

  Node = FdtNodeOffsetByCompatible (
    Fdt, -1, "apple,simple-framebuffer"
    );

  if (Node < 0) {
    return EFI_NOT_FOUND;
  }

  ZeroMem (&Info, sizeof (Info));

  if (!EarlyReadU32 (Fdt, Node, "width", &Info.Width) ||
      !EarlyReadU32 (Fdt, Node, "height", &Info.Height) ||
      !EarlyReadU32 (Fdt, Node, "stride", &Stride)) {
    return EFI_COMPROMISED_DATA;
  }

  if (!Info.Width ||
      !Info.Height ||
      !Stride ||
      (Stride & 3) ||
      Stride / 4 < Info.Width ||
      (UINT64)Stride * Info.Height > Fb.Size) {
    return EFI_COMPROMISED_DATA;
  }

  Format = FdtGetProp (
    Fdt, Node, "format", &Length
    );

  if (Format == NULL) {
    return EFI_NOT_FOUND;
  }

  if (Length == sizeof ("x8r8g8b8") &&
      CompareMem (Format, "x8r8g8b8", Length) == 0) {
    Info.PixelFormat =
      PixelBlueGreenRedReserved8BitPerColor;
  } else if (
      Length == sizeof ("x8b8g8r8") &&
      CompareMem (Format, "x8b8g8r8", Length) == 0) {
    Info.PixelFormat =
      PixelRedGreenBlueReserved8BitPerColor;
  } else {
    return EFI_UNSUPPORTED;
  }

  Info.Base = Fb.Base;
  Info.Size = (UINTN)Fb.Size;
  Info.PixelsPerScanLine = Stride / 4;

  // Preserve validated framebuffer information for DXE.
  if (BuildGuidDataHob (
        &mAppleFramebufferHobGuid,
        &Info,
        sizeof (Info)
        ) == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  // Draw a small RGB marker at the top of the screen.
  Pixels = (volatile UINT32 *)(UINTN)Info.Base;
  Height = Info.Height < 48 ? Info.Height : 48;

  for (Y = 0; Y < Height; Y++) {
    if (Y < 16) {
      Color = 0x00FF0000;
    } else if (Y < 32) {
      Color = 0x0000FF00;
    } else {
      Color = 0x000000FF;
    }

    if (Info.PixelFormat ==
          PixelRedGreenBlueReserved8BitPerColor) {
      Color =
        ((Color & 0xFF) << 16) |
        (Color & 0xFF00) |
        ((Color >> 16) & 0xFF);
    }

    for (X = 0; X < Info.Width; X++) {
      Pixels[(UINTN)Y * Info.PixelsPerScanLine + X] = Color;
    }
  }

  __asm__ volatile ("dsb sy" ::: "memory");

  // Read back one pixel per stripe in the synthetic visual-test profile.
  // This verifies CPU-visible stores, not display-controller scanout.
  for (Y = 0; Y < Height; Y += 16) {
    Color = (Y < 16) ? 0x00FF0000 :
            (Y < 32) ? 0x0000FF00 : 0x000000FF;
    if (Info.PixelFormat == PixelRedGreenBlueReserved8BitPerColor) {
      Color = ((Color & 0xFF) << 16) | (Color & 0xFF00) |
              ((Color >> 16) & 0xFF);
    }
    if (Pixels[(UINTN)Y * Info.PixelsPerScanLine] != Color) {
      return EFI_DEVICE_ERROR;
    }
  }

  return EFI_SUCCESS;
}

#endif
