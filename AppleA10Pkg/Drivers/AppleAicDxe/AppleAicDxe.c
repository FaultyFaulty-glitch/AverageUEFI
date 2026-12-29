/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#include <PiDxe.h>

#include <Protocol/Cpu.h>
#include <Protocol/DebugSupport.h>
#include <Protocol/HardwareInterrupt.h>

#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/DxeServicesTableLib.h>

#include "AppleAicController.h"
#include "AppleAicFdt.h"
#include "AppleAicMmio.h"
#include "AppleAicRegisters.h"

#define AIC_SW_CLEAR      0x4080
#define AIC_IPI_ACK_REG   0x200C
#define AIC_IPI_MASK_REG  0x2024
#define AIC_IPI_BITS      0x80000001U

STATIC AIC_MMIO mMmio;
STATIC EFI_CPU_ARCH_PROTOCOL *mCpu;
STATIC EFI_EVENT mExitEvent;
STATIC UINT32 mIrqCount;
STATIC BOOLEAN mActive;

STATIC VOID
QuiesceController(VOID)
{
    UINT32 I;

    for (I = 0; I < mIrqCount; I += 32) {
        AicMmioWrite(
            &mMmio,
            AIC_MASK_SET + AIC_MASK_OFFSET(I),
            MAX_UINT32
        );
    }

    for (I = 0; I < mIrqCount; I += 32) {
        AicMmioWrite(
            &mMmio,
            AIC_SW_CLEAR + AIC_MASK_OFFSET(I),
            MAX_UINT32
        );
    }

    AicMmioWrite(
        &mMmio, AIC_IPI_MASK_REG, AIC_IPI_BITS);

    AicMmioWrite(
        &mMmio, AIC_IPI_ACK_REG, AIC_IPI_BITS);
}

STATIC VOID EFIAPI
AppleIrqHandler(
    CONST EFI_EXCEPTION_TYPE Type,
    CONST EFI_SYSTEM_CONTEXT Context
)
{
    (VOID)Type;

    if (mActive) {
        AppleAicControllerDispatch(Context);
    }
}

STATIC VOID EFIAPI
OnExitBootServices(
    EFI_EVENT Event,
    VOID *Context
)
{
    (VOID)Event;
    (VOID)Context;

    mActive = FALSE;

    QuiesceController();
}

EFI_STATUS EFIAPI
AppleAicInitialize(
    EFI_HANDLE ImageHandle,
    EFI_SYSTEM_TABLE *SystemTable
)
{
    EFI_STATUS Status;
    EFI_HANDLE Handle = NULL;
    EFI_TPL OldTpl;

    VOID *Existing;

    APPLE_AIC_REGION Region;
    EFI_GCD_MEMORY_SPACE_DESCRIPTOR Descriptor;

    // Never replace an already installed controller.
    Status = gBS->LocateProtocol(
        &gHardwareInterruptProtocolGuid,
        NULL,
        &Existing
    );

    if (!EFI_ERROR(Status)) {
        return EFI_ALREADY_STARTED;
    }

    Status = AppleAicDiscoverFdt(&Region);

    if (EFI_ERROR(Status)) {
        return Status;
    }

    // Require an existing platform MMIO mapping.
    Status = gDS->GetMemorySpaceDescriptor(
        Region.Base,
        &Descriptor
    );

    if (EFI_ERROR(Status)) {
        return Status;
    }

    if (Descriptor.GcdMemoryType !=
            EfiGcdMemoryTypeMemoryMappedIo ||
        Region.Base < Descriptor.BaseAddress ||
        Region.Size > Descriptor.Length ||
        Region.Base - Descriptor.BaseAddress >
            Descriptor.Length - Region.Size ||
        !(Descriptor.Attributes & EFI_MEMORY_UC)) {

        return EFI_UNSUPPORTED;
    }

    if (!AicMmioInitialize(
            &mMmio, Region.Base, Region.Size)) {
        return EFI_DEVICE_ERROR;
    }

    Status = gBS->LocateProtocol(
        &gEfiCpuArchProtocolGuid,
        NULL,
        (VOID **)&mCpu
    );

    if (EFI_ERROR(Status)) {
        return Status;
    }

    // Platform bring-up must establish exclusive IRQ ownership.
    OldTpl = gBS->RaiseTPL(TPL_HIGH_LEVEL);

    Status = mCpu->RegisterInterruptHandler(
        mCpu,
        EXCEPT_AARCH64_IRQ,
        AppleIrqHandler
    );

    if (EFI_ERROR(Status)) {
        gBS->RestoreTPL(OldTpl);
        return Status;
    }

    if (!AppleAicControllerInitialize(
            AicMmioRead,
            AicMmioWrite,
            &mMmio)) {

        Status = EFI_DEVICE_ERROR;
        goto RemoveHandler;
    }

    mIrqCount = AicMmioRead(
        &mMmio, AIC_INFO) & 0xFFFFU;

    QuiesceController();

    if (mMmio.Fault) {
        Status = EFI_DEVICE_ERROR;
        goto RemoveHandler;
    }

    mActive = TRUE;

    gBS->RestoreTPL(OldTpl);

    Status = gBS->CreateEvent(
        EVT_SIGNAL_EXIT_BOOT_SERVICES,
        TPL_NOTIFY,
        OnExitBootServices,
        NULL,
        &mExitEvent
    );

    if (EFI_ERROR(Status)) {
        goto Cleanup;
    }

    Status = gBS->InstallMultipleProtocolInterfaces(
        &Handle,
        &gHardwareInterruptProtocolGuid,
        &gAppleAicProtocol,
        NULL
    );

    if (EFI_ERROR(Status)) {
        gBS->CloseEvent(mExitEvent);
        goto Cleanup;
    }

    DEBUG((
        DEBUG_INFO,
        "AverageUEFI: AppleAicDxe initialized\n"
    ));

    return EFI_SUCCESS;

Cleanup:
    OldTpl = gBS->RaiseTPL(TPL_HIGH_LEVEL);

    mActive = FALSE;
    QuiesceController();

RemoveHandler:
    if (EFI_ERROR(mCpu->RegisterInterruptHandler(
            mCpu, EXCEPT_AARCH64_IRQ, NULL))) {
        CpuDeadLoop();
    }

    gBS->RestoreTPL(OldTpl);

    return Status;
}
