/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef VRC7_SNAPSHOT_H
#define VRC7_SNAPSHOT_H

#include "emu2413.h"
#include "vrc7_worker.h"

struct vrc7_clock {
    uint32_t rd, wr, sample, native;
    unsigned fraction;
    int output;
};

struct vrc7_snapshot {
    struct vrc7_clock clock;
    uint32_t until_cycle, events_written, pcm_read;
    OPLL fm;
    struct vrc7_event events[VRC7_EVENT_COUNT];
    int16_t pcm[VRC7_PCM_COUNT];
};

#define VRC7_STATE_ALIGN 8u

enum vrc7_state_command { VRC7_STATE_IDLE, VRC7_STATE_SAVE, VRC7_STATE_CHECK, VRC7_STATE_LOAD };

#endif
