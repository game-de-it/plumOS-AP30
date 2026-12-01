/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include "vrc7_worker.h"
#include "vrc7_snapshot.h"
#include "hifi_proto.h"
#include <stdbool.h>
#include <string.h>

/* Core B views its instruction RAM at zero. Core A addresses the shared
 * block through the same RAM's physical high address. */
static volatile struct vrc7_shared *const shared = (void *)VRC7_SHARED_OFFSET;
static OPLL fm;
extern uint32_t _sbss, _ebss;

void vrc7_worker_reset(void);
static void fault(void);

__attribute__((section(".vectors"), used))
static void (*const vectors[16])(void) = {
    (void (*)(void))VRC7_RESERVED_BYTES, vrc7_worker_reset,
    [2 ... 15] = fault,
};

static void fault(void)
{
    shared->fault = 1;
    for (;;)
        __asm volatile ("wfi");
}

static void snapshot_command(struct vrc7_clock *clock)
{
    unsigned command = shared->state_command;
    uintptr_t address = shared->state_address;
    bool valid = address >= HP_OUT_BASE && address <= HP_OUT_BASE + HP_OUT_SIZE - sizeof(struct vrc7_snapshot) &&
                 !(address % VRC7_STATE_ALIGN);
    struct vrc7_snapshot *state = (void *)address;
    vrc7_barrier();
    if (valid && command == VRC7_STATE_SAVE) {
        state->clock = *clock;
        state->until_cycle = shared->until_cycle;
        state->events_written = shared->events_written;
        state->pcm_read = shared->pcm_read;
        state->fm = fm;
        memcpy(state->events, (const void *)shared->events, sizeof state->events);
        memcpy(state->pcm, (const void *)shared->pcm, sizeof state->pcm);
    } else if (valid && (command == VRC7_STATE_CHECK || command == VRC7_STATE_LOAD)) {
        valid = state->events_written - state->clock.rd <= VRC7_EVENT_COUNT &&
                state->clock.wr - state->pcm_read <= VRC7_PCM_COUNT &&
                state->clock.fraction < 44100u * 11 && OPLL_validateVrc7State(&fm, &state->fm);
        if (valid && command == VRC7_STATE_LOAD) {
            *clock = state->clock;
            fm = state->fm;
            memcpy((void *)shared->events, state->events, sizeof state->events);
            memcpy((void *)shared->pcm, state->pcm, sizeof state->pcm);
            shared->until_cycle = state->until_cycle;
            shared->events_written = state->events_written;
            shared->events_read = clock->rd;
            shared->pcm_written = clock->wr;
            shared->pcm_read = state->pcm_read;
        }
    } else {
        valid = false;
    }
    shared->state_valid = valid;
    vrc7_barrier();
    shared->state_command = VRC7_STATE_IDLE;
}

void vrc7_worker_reset(void)
{
    for (volatile uint32_t *p = &_sbss; p < &_ebss; p++)
        *p = 0;

    OPLL_initVrc7(&fm);
    const unsigned clock_numerator = 19687500u, clock_denominator = 44100u * 11;
    struct vrc7_clock clock = {.native = 36};
    vrc7_barrier();
    shared->ready = VRC7_WORKER_READY;

    for (;;) {
        unsigned next_fraction = clock.fraction + clock_numerator;
        unsigned cycles = next_fraction / clock_denominator;
        uint32_t target = clock.sample + cycles;
        if ((int32_t)(shared->until_cycle - target) < 0 || clock.wr - shared->pcm_read == VRC7_PCM_COUNT) {
            if (shared->state_command)
                snapshot_command(&clock);
            continue;
        }
        vrc7_barrier();

        clock.sample = target;
        clock.fraction = next_fraction - cycles * clock_denominator;
        while ((int32_t)(clock.sample - clock.native) >= 0) {
            while (clock.rd != shared->events_written) {
                const volatile struct vrc7_event *e = &shared->events[clock.rd & (VRC7_EVENT_COUNT - 1)];
                if ((int32_t)(clock.native - e->cycle) < 0)
                    break;
                unsigned reg = e->reg;
                if (reg == 0xff)
                    OPLL_initVrc7(&fm);
                else
                    OPLL_writeReg(&fm, reg, e->value);
                shared->events_read = ++clock.rd;
            }
            clock.output = OPLL_stepVrc7(&fm);
            clock.native += 36;
        }
        shared->audible += clock.output != 0;
        shared->pcm[clock.wr & (VRC7_PCM_COUNT - 1)] = (int16_t)(clock.output * 2);
        vrc7_barrier();
        shared->pcm_written = ++clock.wr;
    }
}
