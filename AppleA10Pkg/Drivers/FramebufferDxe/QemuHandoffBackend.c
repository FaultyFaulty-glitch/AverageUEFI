
/*
  QEMU framebuffer backend.
  Derived from EDK II QemuRamfbDxe.
  Copyright (c) 2018, Red Hat Inc.
  SPDX-License-Identifier: BSD-2-Clause-Patent
*/

#include "FramebufferBackend.h"
#include <Library/HobLib.h>

EFI_STATUS
AppleFramebufferDiscover (
  OUT FRAMEBUFFER_BACKEND_INFO *Info
  );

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
  VOID *Hob;

  if (!QemuFwCfgIsAvailable ()) {
    return EFI_NOT_FOUND;
  }

  Status = AppleFramebufferDiscover (Info);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Only accept our explicitly mapped QEMU test region.
  Hob = GetFirstGuidHob (&gArmVirtSystemMemorySizeGuid);

  if (Hob == NULL ||
      *(UINT64 *)GET_GUID_HOB_DATA (Hob) != 0x7F000000ULL ||
      Info->Base != 0xBF000000ULL ||
      Info->Size != 0x400000 ||
      Info->PixelFormat !=
        PixelBlueGreenRedReserved8BitPerColor) {
    return EFI_UNSUPPORTED;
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
  // Loader-owned memory must not be freed.
  (VOID)Info;
}

CONST EFI_GUID *
FramebufferBackendDeviceGuid (VOID)
{
  return &gQemuRamfbGuid;
}
