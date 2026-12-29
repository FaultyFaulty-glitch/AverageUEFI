/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_CORE_H
#define APPLE_AIC_CORE_H

#ifdef AVERAGE_HOST_TEST
#include <stdint.h>
typedef uint32_t UINT32;
typedef int BOOLEAN;
#define TRUE 1
#define FALSE 0
#else
#include <Base.h>
#endif

BOOLEAN
AppleAicDecodeIrq(
    UINT32 Event,
    UINT32 IrqCount,
    UINT32 *Source
);

#endif
