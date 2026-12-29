/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include "FramebufferBackend.h"

#include <Protocol/FdtClient.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>

STATIC
EFI_STATUS
ReadProperty32 (
  FDT_CLIENT_PROTOCOL *Fdt,
  INT32 Node,
  CONST CHAR8 *Name,
  UINT32 *Value
  )
{
  CONST VOID *Prop;
  UINT32 Length;
  EFI_STATUS Status;

  Status = Fdt->GetNodeProperty (
    Fdt, Node, Name, &Prop, &Length
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (Length != 4) {
    return EFI_COMPROMISED_DATA;
  }

  *Value = SwapBytes32 (
    ReadUnaligned32 ((CONST UINT32 *)Prop)
    );

  return EFI_SUCCESS;
}

EFI_STATUS
AppleFramebufferDiscover (
  OUT FRAMEBUFFER_BACKEND_INFO *Info
  )
{
  EFI_STATUS Status;
  FDT_CLIENT_PROTOCOL *Fdt;
  INT32 Node;
  CONST VOID *Prop;
  UINT32 Length;
  UINT32 Stride;
  CONST UINT32 *Reg;
  UINT64 Base, Size;

  if (Info == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  ZeroMem (Info, sizeof (*Info));

  Status = gBS->LocateProtocol (
    &gFdtClientProtocolGuid,
    NULL,
    (VOID **)&Fdt
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Fdt->FindCompatibleNode (
    Fdt, "apple,simple-framebuffer", &Node
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  // This prototype does not support memory-region overrides.
  Status = Fdt->GetNodeProperty (
    Fdt, Node, "memory-region", &Prop, &Length
    );

  if (Status != EFI_NOT_FOUND) {
    return EFI_UNSUPPORTED;
  }

  Status = Fdt->GetNodeProperty (
    Fdt, Node, "reg", &Prop, &Length
    );

  if (EFI_ERROR (Status) || Length != 16) {
    return EFI_COMPROMISED_DATA;
  }

  Reg = (CONST UINT32 *)Prop;

  Base = ((UINT64)SwapBytes32 (
    ReadUnaligned32 (&Reg[0])) << 32)
    | SwapBytes32 (ReadUnaligned32 (&Reg[1]));

  Size = ((UINT64)SwapBytes32 (
    ReadUnaligned32 (&Reg[2])) << 32)
    | SwapBytes32 (ReadUnaligned32 (&Reg[3]));

  if (!Base || !Size || Size > MAX_UINTN ||
      Base > MAX_UINT64 - Size ||
      (Base & 3)) {
    return EFI_COMPROMISED_DATA;
  }

  if (EFI_ERROR (ReadProperty32 (
        Fdt, Node, "width", &Info->Width)) ||
      EFI_ERROR (ReadProperty32 (
        Fdt, Node, "height", &Info->Height)) ||
      EFI_ERROR (ReadProperty32 (
        Fdt, Node, "stride", &Stride))) {
    return EFI_COMPROMISED_DATA;
  }

  if (!Info->Width || !Info->Height ||
      !Stride || (Stride & 3) ||
      Stride / 4 < Info->Width ||
      (UINT64)Stride * Info->Height > Size) {
    return EFI_COMPROMISED_DATA;
  }

  Status = Fdt->GetNodeProperty (
    Fdt, Node, "format", &Prop, &Length
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (Length == sizeof ("x8r8g8b8") &&
      CompareMem (Prop, "x8r8g8b8", Length) == 0) {
    Info->PixelFormat =
      PixelBlueGreenRedReserved8BitPerColor;
  } else if (
      Length == sizeof ("x8b8g8r8") &&
      CompareMem (Prop, "x8b8g8r8", Length) == 0) {
    Info->PixelFormat =
      PixelRedGreenBlueReserved8BitPerColor;
  } else {
    return EFI_UNSUPPORTED;
  }

  Info->Base = Base;
  Info->Size = (UINTN)Size;
  Info->PixelsPerScanLine = Stride / 4;

  return EFI_SUCCESS;
}
