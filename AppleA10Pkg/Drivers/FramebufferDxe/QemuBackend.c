
/*
  QEMU framebuffer backend.
  Derived from EDK II QemuRamfbDxe.
  Copyright (c) 2018, Red Hat Inc.
  SPDX-License-Identifier: BSD-2-Clause-Patent
*/

#include "FramebufferBackend.h"

#include <Library/BaseLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/QemuFwCfgLib.h>
#include <Guid/QemuRamfb.h>

#pragma pack(1)
typedef struct {
  UINT64 Address;
  UINT32 FourCC;
  UINT32 Flags;
  UINT32 Width;
  UINT32 Height;
  UINT32 Stride;
} RAMFB_CONFIG;
#pragma pack()

STATIC FIRMWARE_CONFIG_ITEM mFwCfgItem;

EFI_STATUS
FramebufferBackendAcquire (
  OUT FRAMEBUFFER_BACKEND_INFO *Info
  )
{
  EFI_STATUS Status;
  UINTN FwCfgSize;
  UINTN Pages;

  if (Info == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (!QemuFwCfgIsAvailable ()) {
    return EFI_NOT_FOUND;
  }

  Status = QemuFwCfgFindFile (
    "etc/ramfb", &mFwCfgItem, &FwCfgSize
    );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (FwCfgSize != sizeof (RAMFB_CONFIG)) {
    return EFI_PROTOCOL_ERROR;
  }

  Info->Width = 750;
  Info->Height = 1334;
  Info->PixelsPerScanLine = 768;
  Info->PixelFormat = PixelBlueGreenRedReserved8BitPerColor;

  Pages = EFI_SIZE_TO_PAGES (
    Info->PixelsPerScanLine * Info->Height * 4
    );

  Info->Size = EFI_PAGES_TO_SIZE (Pages);
  Info->Base = (EFI_PHYSICAL_ADDRESS)(UINTN)
    AllocateReservedPages (Pages);

  if (Info->Base == 0) {
    return EFI_OUT_OF_RESOURCES;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
FramebufferBackendPublish (
  IN CONST FRAMEBUFFER_BACKEND_INFO *Info
  )
{
  RAMFB_CONFIG Config;

  Config.Address = SwapBytes64 (Info->Base);
  Config.FourCC = SwapBytes32 (0x34325258);
  Config.Flags = 0;
  Config.Width = SwapBytes32 (Info->Width);
  Config.Height = SwapBytes32 (Info->Height);
  Config.Stride = SwapBytes32 (Info->PixelsPerScanLine * 4);

  QemuFwCfgSelectItem (mFwCfgItem);
  QemuFwCfgWriteBytes (sizeof (Config), &Config);

  return EFI_SUCCESS;
}

VOID
FramebufferBackendRelease (
  IN CONST FRAMEBUFFER_BACKEND_INFO *Info
  )
{
  if (Info->Base != 0) {
    FreePages (
      (VOID *)(UINTN)Info->Base,
      EFI_SIZE_TO_PAGES (Info->Size)
      );
  }
}

CONST EFI_GUID *
FramebufferBackendDeviceGuid (VOID)
{
  return &gQemuRamfbGuid;
}
