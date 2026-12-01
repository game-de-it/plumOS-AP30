/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#pragma once

#include <stdint.h>

#define VRC7_RESERVED_BYTES 0xc000u
#define VRC7_SHARED_OFFSET  0x9800u
#define VRC7_EVENT_COUNT    256u
#define VRC7_PCM_COUNT      2048u
#define VRC7_WORKER_READY   0x56524337u

struct vrc7_event {
    uint32_t cycle;
    uint8_t reg, value;
};

struct vrc7_shared {
    uint32_t ready, until_cycle, events_written, events_read, pcm_written, pcm_read;
    uint32_t audible, fault;
    uint32_t state_command, state_address, state_valid;
    struct vrc7_event events[VRC7_EVENT_COUNT];
    int16_t pcm[VRC7_PCM_COUNT];
};

_Static_assert(VRC7_SHARED_OFFSET + sizeof(struct vrc7_shared) <= 0xb400u,
               "leave a stack below the worker's ROM boundary");

static inline void vrc7_barrier(void)
{
    __asm volatile("dmb sy" ::: "memory");
}

int vrc7_worker_start(void);
void vrc7_worker_stop(void);
void vrc7_worker_publish(uint32_t cycle);
void vrc7_worker_write(uint32_t cycle, uint8_t reg, uint8_t value);
int vrc7_worker_read(void);
int vrc7_worker_failed(void);
void vrc7_statistics(uint32_t *writes, uint32_t *lost, uint32_t *signal);

struct state_stream;
void vrc7_worker_snapshot(struct state_stream *state);
