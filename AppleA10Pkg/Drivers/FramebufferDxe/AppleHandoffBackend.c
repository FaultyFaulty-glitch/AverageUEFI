/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <PiDxe.h>
#include <Library/HobLib.h>
#include <Library/BaseMemoryLib.h>

#include "AppleFramebufferHandoff.h"

STATIC EFI_GUID mDeviceGuid = {
  0x972faf18, 0x461a, 0x4195,
  {0x83, 0x1a, 0xda, 0x65, 0x23, 0x18, 0x72, 0x92}
};

EFI_STATUS
FramebufferBackendAcquire (
  OUT FRAMEBUFFER_BACKEND_INFO *Info
  )
{
  VOID *Hob;

  if (Info == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Hob = GetFirstGuidHob (
    &mAppleFramebufferHobGuid
    );

  if (Hob == NULL) {
    return EFI_NOT_FOUND;
  }

  if (GET_GUID_HOB_DATA_SIZE (Hob) != sizeof (*Info)) {
    return EFI_COMPROMISED_DATA;
  }

  CopyMem (
    Info,
    GET_GUID_HOB_DATA (Hob),
    sizeof (*Info)
    );

  return EFI_SUCCESS;
}

EFI_STATUS
FramebufferBackendPublish (
  IN CONST FRAMEBUFFER_BACKEND_INFO *Info
  )
{
  // Display scanout was established by the loader.
  return Info ? EFI_SUCCESS : EFI_INVALID_PARAMETER;
}

VOID
FramebufferBackendRelease (
  IN CONST FRAMEBUFFER_BACKEND_INFO *Info
  )
{
  // Loader-owned framebuffer: never free it.
  (VOID)Info;
}

CONST EFI_GUID *
FramebufferBackendDeviceGuid (VOID)
{
  return &mDeviceGuid;
}
