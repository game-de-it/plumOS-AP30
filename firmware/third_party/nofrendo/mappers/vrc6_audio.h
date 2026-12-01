/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "nes/nes.h"

void vrc6_audio_attach(void);
void vrc6_audio_write(uint16 address, uint8 value);

typedef struct {
    uint32 writes;
    uint32 dropped;
    uint32 audible[3];
} vrc6_audio_stats_t;

vrc6_audio_stats_t vrc6_audio_stats(void);
