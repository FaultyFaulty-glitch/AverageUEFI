
/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#ifndef AVERAGE_FRAMEBUFFER_BACKEND_H
#define AVERAGE_FRAMEBUFFER_BACKEND_H

#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>

typedef struct {
  EFI_PHYSICAL_ADDRESS Base;
  UINTN Size;
  UINT32 Width;
  UINT32 Height;
  UINT32 PixelsPerScanLine;
  EFI_GRAPHICS_PIXEL_FORMAT PixelFormat;
} FRAMEBUFFER_BACKEND_INFO;

EFI_STATUS
FramebufferBackendAcquire (
  OUT FRAMEBUFFER_BACKEND_INFO *Info
  );

EFI_STATUS
FramebufferBackendPublish (
  IN CONST FRAMEBUFFER_BACKEND_INFO *Info
  );

VOID
FramebufferBackendRelease (
  IN CONST FRAMEBUFFER_BACKEND_INFO *Info
  );

CONST EFI_GUID *
FramebufferBackendDeviceGuid (VOID);

#endif
