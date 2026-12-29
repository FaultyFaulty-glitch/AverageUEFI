/** @file
  This driver is a implementation of the Graphics Output Protocol
  for the QEMU ramfb device.

  Copyright (c) 2018, Red Hat Inc.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Protocol/GraphicsOutput.h>

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/FrameBufferBltLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "FramebufferBackend.h"



STATIC FRAMEBUFFER_BACKEND_INFO mBackendFramebuffer;

STATIC EFI_HANDLE              mRamfbHandle;
STATIC EFI_HANDLE              mGopHandle;
STATIC FRAME_BUFFER_CONFIGURE  *mAverageFramebufferFrameBufferBltConfigure;
STATIC UINTN                   mAverageFramebufferFrameBufferBltConfigureSize;


STATIC EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  mAverageFramebufferModeInfo[] = {
  { 0, 0, 0 },
};

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE  mAverageFramebufferMode = {
  ARRAY_SIZE (mAverageFramebufferModeInfo),                // MaxMode
  0,                                              // Mode
  mAverageFramebufferModeInfo,                             // Info
  sizeof (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION),  // SizeOfInfo
};

STATIC
EFI_STATUS
EFIAPI
AverageFramebufferGraphicsOutputQueryMode (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL          *This,
  IN  UINT32                                ModeNumber,
  OUT UINTN                                 *SizeOfInfo,
  OUT EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  **Info
  )
{
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  *ModeInfo;

  if ((Info == NULL) || (SizeOfInfo == NULL) ||
      (ModeNumber >= mAverageFramebufferMode.MaxMode))
  {
    return EFI_INVALID_PARAMETER;
  }

  ModeInfo = &mAverageFramebufferModeInfo[ModeNumber];

  *Info = AllocateCopyPool (
            sizeof (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION),
            ModeInfo
            );
  if (*Info == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  *SizeOfInfo = sizeof (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
AverageFramebufferGraphicsOutputSetMode (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL  *This,
  IN  UINT32                        ModeNumber
  )
{
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  *ModeInfo;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL         Black;
  RETURN_STATUS                         Status;

  if (ModeNumber >= mAverageFramebufferMode.MaxMode) {
    return EFI_UNSUPPORTED;
  }

  ModeInfo = &mAverageFramebufferModeInfo[ModeNumber];

  DEBUG ((
    DEBUG_INFO,
    "Ramfb: SetMode %u (%ux%u)\n",
    ModeNumber,
    ModeInfo->HorizontalResolution,
    ModeInfo->VerticalResolution
    ));



  Status = FrameBufferBltConfigure (
             (VOID *)(UINTN)mAverageFramebufferMode.FrameBufferBase,
             ModeInfo,
             mAverageFramebufferFrameBufferBltConfigure,
             &mAverageFramebufferFrameBufferBltConfigureSize
             );

  if (Status == RETURN_BUFFER_TOO_SMALL) {
    if (mAverageFramebufferFrameBufferBltConfigure != NULL) {
      FreePool (mAverageFramebufferFrameBufferBltConfigure);
    }

    mAverageFramebufferFrameBufferBltConfigure =
      AllocatePool (mAverageFramebufferFrameBufferBltConfigureSize);
    if (mAverageFramebufferFrameBufferBltConfigure == NULL) {
      mAverageFramebufferFrameBufferBltConfigureSize = 0;
      return EFI_OUT_OF_RESOURCES;
    }

    Status = FrameBufferBltConfigure (
               (VOID *)(UINTN)mAverageFramebufferMode.FrameBufferBase,
               ModeInfo,
               mAverageFramebufferFrameBufferBltConfigure,
               &mAverageFramebufferFrameBufferBltConfigureSize
               );
  }

  if (RETURN_ERROR (Status)) {
    ASSERT (Status == RETURN_UNSUPPORTED);
    return Status;
  }

  mAverageFramebufferMode.Mode = ModeNumber;
  mAverageFramebufferMode.Info = ModeInfo;

  Status = FramebufferBackendPublish (&mBackendFramebuffer);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  //
  // clear screen
  //
  ZeroMem (&Black, sizeof (Black));
  Status = FrameBufferBlt (
             mAverageFramebufferFrameBufferBltConfigure,
             &Black,
             EfiBltVideoFill,
             0,                               // SourceX -- ignored
             0,                               // SourceY -- ignored
             0,                               // DestinationX
             0,                               // DestinationY
             ModeInfo->HorizontalResolution,  // Width
             ModeInfo->VerticalResolution,    // Height
             0                                // Delta -- ignored
             );
  if (RETURN_ERROR (Status)) {
    DEBUG ((
      DEBUG_WARN,
      "%a: clearing the screen failed: %r\n",
      __func__,
      Status
      ));
    return Status;
  }

  // Order framebuffer stores before returning to the caller.
  MemoryFence ();

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
AverageFramebufferGraphicsOutputBlt (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL       *This,
  IN  EFI_GRAPHICS_OUTPUT_BLT_PIXEL      *BltBuffer  OPTIONAL,
  IN  EFI_GRAPHICS_OUTPUT_BLT_OPERATION  BltOperation,
  IN  UINTN                              SourceX,
  IN  UINTN                              SourceY,
  IN  UINTN                              DestinationX,
  IN  UINTN                              DestinationY,
  IN  UINTN                              Width,
  IN  UINTN                              Height,
  IN  UINTN                              Delta
  )
{
  RETURN_STATUS Status;

  Status = FrameBufferBlt (
           mAverageFramebufferFrameBufferBltConfigure,
           BltBuffer,
           BltOperation,
           SourceX,
           SourceY,
           DestinationX,
           DestinationY,
           Width,
           Height,
           Delta
           );

  if (!RETURN_ERROR (Status) && BltOperation != EfiBltVideoToBltBuffer) {
    // The reserved-framebuffer profiles use non-cacheable memory.
    // Ordering is not a substitute for cache clean on a cacheable backend.
    MemoryFence ();
  }

  return Status;
}

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL  mAverageFramebufferGraphicsOutput = {
  AverageFramebufferGraphicsOutputQueryMode,
  AverageFramebufferGraphicsOutputSetMode,
  AverageFramebufferGraphicsOutputBlt,
  &mAverageFramebufferMode,
};

EFI_STATUS
EFIAPI
InitializeAverageFramebuffer (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_DEVICE_PATH_PROTOCOL  *RamfbDevicePath;
  EFI_DEVICE_PATH_PROTOCOL  *GopDevicePath;
  VOID                      *DevicePath;
  VENDOR_DEVICE_PATH        VendorDeviceNode;
  ACPI_ADR_DEVICE_PATH      AcpiDeviceNode;
  EFI_STATUS                Status;
  Status = FramebufferBackendAcquire (&mBackendFramebuffer);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  mAverageFramebufferMode.FrameBufferBase = mBackendFramebuffer.Base;
  mAverageFramebufferMode.FrameBufferSize = mBackendFramebuffer.Size;

  mAverageFramebufferModeInfo[0].HorizontalResolution =
    mBackendFramebuffer.Width;
  mAverageFramebufferModeInfo[0].VerticalResolution =
    mBackendFramebuffer.Height;
  mAverageFramebufferModeInfo[0].PixelsPerScanLine =
    mBackendFramebuffer.PixelsPerScanLine;
  mAverageFramebufferModeInfo[0].PixelFormat =
    mBackendFramebuffer.PixelFormat;

  Status = AverageFramebufferGraphicsOutputSetMode (
    &mAverageFramebufferGraphicsOutput, 0
    );

  if (EFI_ERROR (Status)) {
    goto FreeFramebuffer;
  }

  //
  // ramfb vendor devpath
  //
  VendorDeviceNode.Header.Type    = HARDWARE_DEVICE_PATH;
  VendorDeviceNode.Header.SubType = HW_VENDOR_DP;
  CopyGuid (&VendorDeviceNode.Guid, FramebufferBackendDeviceGuid ());
  SetDevicePathNodeLength (
    &VendorDeviceNode.Header,
    sizeof (VENDOR_DEVICE_PATH)
    );

  RamfbDevicePath = AppendDevicePathNode (
                      NULL,
                      (EFI_DEVICE_PATH_PROTOCOL *)&VendorDeviceNode
                      );
  if (RamfbDevicePath == NULL) {
    Status = EFI_OUT_OF_RESOURCES;
    goto FreeFramebuffer;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (
                  &mRamfbHandle,
                  &gEfiDevicePathProtocolGuid,
                  RamfbDevicePath,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "Ramfb: install Ramfb Vendor DevicePath failed: %r\n",
      Status
      ));
    goto FreeRamfbDevicePath;
  }

  //
  // gop devpath + protocol
  //
  AcpiDeviceNode.Header.Type    = ACPI_DEVICE_PATH;
  AcpiDeviceNode.Header.SubType = ACPI_ADR_DP;
  AcpiDeviceNode.ADR            = ACPI_DISPLAY_ADR (
                                    1,                                      // DeviceIdScheme
                                    0,                                      // HeadId
                                    0,                                      // NonVgaOutput
                                    1,                                      // BiosCanDetect
                                    0,                                      // VendorInfo
                                    ACPI_ADR_DISPLAY_TYPE_EXTERNAL_DIGITAL, // Type
                                    0,                                      // Port
                                    0                                       // Index
                                    );
  SetDevicePathNodeLength (
    &AcpiDeviceNode.Header,
    sizeof (ACPI_ADR_DEVICE_PATH)
    );

  GopDevicePath = AppendDevicePathNode (
                    RamfbDevicePath,
                    (EFI_DEVICE_PATH_PROTOCOL *)&AcpiDeviceNode
                    );
  if (GopDevicePath == NULL) {
    Status = EFI_OUT_OF_RESOURCES;
    goto FreeRamfbHandle;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (
                  &mGopHandle,
                  &gEfiDevicePathProtocolGuid,
                  GopDevicePath,
                  &gEfiGraphicsOutputProtocolGuid,
                  &mAverageFramebufferGraphicsOutput,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "Ramfb: install GOP DevicePath failed: %r\n",
      Status
      ));
    goto FreeGopDevicePath;
  }

  Status = gBS->OpenProtocol (
                  mRamfbHandle,
                  &gEfiDevicePathProtocolGuid,
                  &DevicePath,
                  gImageHandle,
                  mGopHandle,
                  EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Ramfb: OpenProtocol failed: %r\n", Status));
    goto FreeGopHandle;
  }

  return EFI_SUCCESS;

FreeGopHandle:
  gBS->UninstallMultipleProtocolInterfaces (
         mGopHandle,
         &gEfiDevicePathProtocolGuid,
         GopDevicePath,
         &gEfiGraphicsOutputProtocolGuid,
         &mAverageFramebufferGraphicsOutput,
         NULL
         );
FreeGopDevicePath:
  FreePool (GopDevicePath);
FreeRamfbHandle:
  gBS->UninstallMultipleProtocolInterfaces (
         mRamfbHandle,
         &gEfiDevicePathProtocolGuid,
         RamfbDevicePath,
         NULL
         );
FreeRamfbDevicePath:
  FreePool (RamfbDevicePath);
FreeFramebuffer:
  if (mAverageFramebufferFrameBufferBltConfigure != NULL) {
    FreePool (mAverageFramebufferFrameBufferBltConfigure);
  }
  FramebufferBackendRelease (&mBackendFramebuffer);
  return Status;
}
