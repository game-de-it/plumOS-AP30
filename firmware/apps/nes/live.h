/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#pragma once

#include <stdbool.h>
#include <stdint.h>

struct nes_live_stats {
    uint32_t magic, version, frames, milliseconds, max_late_us, late_frames;
    uint32_t ring_underruns, i2s_underruns, cpu_us, audio_us, lcd_us;
    uint32_t fm_writes, fm_dropped, fm_samples;
};

extern struct nes_live_stats nes_live_stats;
void nes_live_start(void);
bool nes_live_stop_requested(void);
