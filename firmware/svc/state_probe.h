/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef STATE_PROBE_H
#define STATE_PROBE_H

#include "machine_state.h"

#define STATE_PROBE_FRAMES 60

struct state_probe {
    uint32_t video, audio, expected_video, expected_audio;
    unsigned audible, phase;
};

void state_probe_hash(uint32_t *hash, const void *data, unsigned size);
void state_probe_pcm(struct state_probe *probe, const int16_t *pcm, unsigned count);
bool state_probe_step(struct state_probe *probe, const char *prefix, uint32_t id, state_codec codec,
                      uint32_t *frame, uint32_t checkpoint);

#endif
