/* SPDX-License-Identifier: BSD-2-Clause-Patent */

#ifndef APPLE_AIC_REGISTERS_H
#define APPLE_AIC_REGISTERS_H

#define AIC_INFO          0x0004
#define AIC_WHOAMI        0x2000
#define AIC_EVENT         0x2004
#define AIC_TARGET        0x3000
#define AIC_MASK_SET      0x4100
#define AIC_MASK_CLR      0x4180

#define AIC_EVENT_IRQ     1
#define AIC_EVENT_IPI     4

#define AIC_EVENT_TYPE(v) (((v) >> 16) & 0xFF)
#define AIC_EVENT_NUM(v)  ((v) & 0xFFFF)

#define AIC_MASK_OFFSET(n) (((n) / 32) * 4)
#define AIC_MASK_BIT(n)    (1U << ((n) % 32))

#endif
