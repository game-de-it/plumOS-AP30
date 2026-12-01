/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include "board_ap30.h"
#include "emmc.h"
#include "hifi.h"
#include "regs.h"
#include "vrc7_snapshot.h"
#include "machine_state.h"
#include "vrc7_core_b_image.h"

#define HIGH_BASE 0x01000000u
static volatile struct vrc7_shared *const shared = (void *)(HIGH_BASE + VRC7_SHARED_OFFSET);
static uint32_t writes, lost;
static int running, failed;

int vrc7_worker_start(void)
{
    _Static_assert(sizeof vrc7_core_b_image <= VRC7_SHARED_OFFSET, "worker code would overlap its mailbox");
    memcpy((void *)HIGH_BASE, vrc7_core_b_image, sizeof vrc7_core_b_image);
    memset((void *)shared, 0, sizeof *shared);
    writes = lost = 0;
    failed = 0;
    vrc7_barrier();
    REG(CRU_SOFTRST(3)) = 0x00040000; /* release core B, ROM preseeding is complete */
    uint32_t start = ticks();
    while (ticks() - start < 500000) {
        if (shared->ready == VRC7_WORKER_READY) {
            running = 1;
            dlog("nes: VRC7 core B ready after %u us", ticks() - start);
            return 0;
        }
        if (shared->fault)
            break;
    }
    dlog("nes: VRC7 core B did not start (fault %u)", shared->fault);
    hifi_stop();
    return -1;
}

void vrc7_worker_stop(void)
{
    if (running) {
        hifi_stop();
        running = 0;
    }
}

void vrc7_worker_publish(uint32_t cycle)
{
    if ((int32_t)(cycle - shared->until_cycle) > 0) {
        vrc7_barrier();
        shared->until_cycle = cycle;
    }
}

void vrc7_worker_write(uint32_t cycle, uint8_t reg, uint8_t value)
{
    uint32_t wr = shared->events_written;
    writes++;
    if (wr - shared->events_read == VRC7_EVENT_COUNT) {
        lost++;
        failed = 1;
        return;
    }
    volatile struct vrc7_event *e = &shared->events[wr & (VRC7_EVENT_COUNT - 1)];
    e->cycle = cycle;
    e->reg = reg;
    e->value = value;
    vrc7_barrier();
    shared->events_written = wr + 1;
}

int vrc7_worker_read(void)
{
    if (failed)
        return 0;
    uint32_t rd = shared->pcm_read;
    if (rd == shared->pcm_written) {
        uint32_t start = ticks();
        while (rd == shared->pcm_written) {
            if (shared->fault || ticks() - start > 12000) {
                dlog("nes: VRC7 core B stalled (fault %u, samples %u/%u, clock %u)",
                     shared->fault, rd, shared->pcm_written, shared->until_cycle);
                failed = 1;
                return 0;
            }
        }
    }
    vrc7_barrier();
    int sample = shared->pcm[rd & (VRC7_PCM_COUNT - 1)];
    shared->pcm_read = rd + 1;
    return sample;
}

int vrc7_worker_failed(void)
{
    return failed;
}

void vrc7_statistics(uint32_t *written, uint32_t *dropped, uint32_t *audible)
{
    *written = writes;
    *dropped = lost;
    *audible = running ? shared->audible : 0;
}

void vrc7_worker_snapshot(struct state_stream *state)
{
    size_t pad = (-(uintptr_t)state->data) & (VRC7_STATE_ALIGN - 1);
    uint8_t zero[7] = {0};
    state_bytes(state, zero, pad);
    void *payload = state_space(state, sizeof(struct vrc7_snapshot));
    if (!payload || !running || failed || shared->state_command) {
        state->ok = false;
        return;
    }
    static const unsigned command[] = {VRC7_STATE_SAVE, VRC7_STATE_CHECK, VRC7_STATE_LOAD};
    shared->state_address = (uintptr_t)payload;
    vrc7_barrier();
    shared->state_command = command[state->op];
    uint32_t start = ticks();
    while (shared->state_command && ticks() - start < 200000)
        wdt_kick();
    vrc7_barrier();
    if (shared->state_command) {
        /* Stop a wedged worker before the menu releases its scratch memory. */
        vrc7_worker_stop();
        failed = 1;
    }
    state->ok = !failed && shared->state_valid;
}
