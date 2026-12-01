/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "vrc6_audio.h"

/* NTSC 2A03 CPU clock is 19687500/11 Hz. Keep writes on the CPU timeline
 * and carry the fractional cycles across PCM samples and video frames. */
#define CPU_CLOCK_NUM 19687500u
#define QUEUE_SIZE 512u

static struct {
    uint32 cycle;
    uint16 addr;
    uint8 value;
} events[QUEUE_SIZE];

struct oscillator {
    unsigned frequency, ticks_left, step, control;
    bool enabled;
};

static struct oscillator channel[3];
static unsigned cycle_remainder, clock_denominator, shift;
static uint32 sample_end, oscillator_time, tail, head;
static bool halted;
static uint8 saw_accumulator;
static int dc;
static vrc6_audio_stats_t stats;

static unsigned steps_in(struct oscillator *o, unsigned clocks)
{
    if (!o->enabled)
        return 0;
    if (clocks < o->ticks_left) {
        o->ticks_left -= clocks;
        return 0;
    }
    unsigned period = (o->frequency >> shift) + 1;
    unsigned elapsed = clocks - o->ticks_left;
    unsigned steps = elapsed / period;
    o->ticks_left = period - (elapsed - steps * period);
    return steps + 1;
}

static void advance(unsigned clocks)
{
    if (!clocks || halted)
        return;
    for (unsigned i = 0; i < 2; i++)
        channel[i].step = (channel[i].step + steps_in(&channel[i], clocks)) & 15;

    struct oscillator *saw = &channel[2];
    unsigned initial = saw->step, steps = steps_in(saw, clocks);
    saw->step = (initial + steps) % 14;
    if (initial + steps >= 14)
        saw_accumulator = (uint8)(saw->step / 2 * saw->control);
    else
        saw_accumulator += (uint8)((saw->step / 2 - initial / 2) * saw->control);
}

static void apply_write(uint16 addr, uint8 value)
{
    if (addr == 0x9003) {
        halted = (value & 1) != 0;
        shift = value & 4 ? 8 : value & 2 ? 4 : 0;
        return;
    }

    unsigned i = (addr >> 12) - 9;
    struct oscillator *o = &channel[i];
    switch (addr & 3) {
    case 0:
        o->control = i == 2 ? value & 63 : value;
        break;
    case 1:
        o->frequency = (o->frequency & 0xf00) | value;
        break;
    case 2:
        o->frequency = (o->frequency & 255) | ((value & 15u) << 8);
        o->enabled = (value & 128) != 0;
        if (!o->enabled) {
            o->step = 0;
            if (i == 2)
                saw_accumulator = 0;
        }
        break;
    }
}

void vrc6_audio_write(uint16 address, uint8 value)
{
    stats.writes++;
    if (head - tail == QUEUE_SIZE) {
        stats.dropped++;
        return;
    }
    unsigned slot = head++ & (QUEUE_SIZE - 1);
    events[slot].cycle = nes6502_getcycles();
    events[slot].addr = address;
    events[slot].value = value;
}

static unsigned pulse(const struct oscillator *o)
{
    unsigned duty = (o->control >> 4) & 7;
    return o->enabled && ((o->control & 128) || o->step <= duty) ? o->control & 15 : 0;
}

static int render_sample(void)
{
    unsigned scaled = cycle_remainder + CPU_CLOCK_NUM;
    unsigned cycles = scaled / clock_denominator;
    cycle_remainder = scaled - cycles * clock_denominator;
    sample_end += cycles;

    while (tail != head) {
        unsigned slot = tail & (QUEUE_SIZE - 1);
        uint32 at = events[slot].cycle;
        if ((int32)(at - sample_end) > 0)
            break;
        if ((int32)(at - oscillator_time) > 0) {
            advance(at - oscillator_time);
            oscillator_time = at;
        }
        apply_write(events[slot].addr, events[slot].value);
        tail++;
    }
    advance(sample_end - oscillator_time);
    oscillator_time = sample_end;

    unsigned p1 = pulse(&channel[0]), p2 = pulse(&channel[1]);
    unsigned saw = channel[2].enabled ? saw_accumulator >> 3 : 0;
#if NES_VRC6_PROFILE
    stats.audible[0] += p1 != 0;
    stats.audible[1] += p2 != 0;
    stats.audible[2] += saw != 0;
#endif
    /* Remove the DAC's DC bias before mixing with the existing 2A03 output. */
    int sample = (int)(p1 + p2 + saw) * 192;
    dc += sample - (dc >> 9);
    return sample - (dc >> 9);
}

static void reset_audio(void)
{
    memset(channel, 0, sizeof channel);
    memset(&stats, 0, sizeof stats);
    for (unsigned i = 0; i < 3; i++)
        channel[i].ticks_left = 1;
    clock_denominator = (unsigned)nes_getptr()->apu->sample_rate * 11;
    oscillator_time = sample_end = nes6502_getcycles();
    cycle_remainder = shift = head = tail = saw_accumulator = 0;
    dc = 0;
    halted = false;
}

void vrc6_audio_attach(void)
{
    static const apuext_t audio = { reset_audio, render_sample };
    reset_audio();
    apu_setext(&audio);
}

vrc6_audio_stats_t vrc6_audio_stats(void)
{
    return stats;
}
