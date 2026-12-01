/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef AP30_SMSPLUS_SHARED_H
#define AP30_SMSPLUS_SHARED_H

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef int8_t int8;
typedef int16_t int16;
typedef int32_t int32;

#include "gg.h"
#include "system.h"
#include "sms.h"
#include "render.h"
#include "vdp.h"
#include "pio.h"
#include "tms.h"

#define ASSERT_LINE 1
#define CLEAR_LINE 0
#define INPUT_LINE_NMI 32
#define INPUT_LINE_IRQ0 0
void psg_stereo_w(int data);
#define IRAM_ATTR
#define MESSAGE_ERROR(...) ((void)0)
#define MESSAGE_INFO(...) ((void)0)
#define MESSAGE_WARN(...) ((void)0)
#define MESSAGE_DEBUG(...) ((void)0)

#endif
