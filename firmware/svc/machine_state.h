/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef MACHINE_STATE_H
#define MACHINE_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum state_op { STATE_SAVE, STATE_CHECK, STATE_LOAD };

struct state_stream {
    uint8_t *data;
    size_t left;
    enum state_op op;
    bool ok;
};

static inline void *state_space(struct state_stream *state, size_t size)
{
    if (!state->ok || size > state->left) {
        state->ok = false;
        return NULL;
    }
    uint8_t *data = state->data;
    state->data += size;
    state->left -= size;
    return data;
}

void state_bytes(struct state_stream *state, void *value, size_t size);
void state_value(struct state_stream *state, void *value, size_t size);

#define STATE_FIELDS(s, object, first, end) \
    state_bytes(s, &(object)->first, offsetof(__typeof__(*(object)), end) - offsetof(__typeof__(*(object)), first))
#define STATE_TAIL(s, object, first) \
    state_bytes(s, &(object)->first, sizeof *(object) - offsetof(__typeof__(*(object)), first))

typedef void (*state_codec)(struct state_stream *state);
const char *state_file(const char *prefix, uint32_t rom_id, state_codec codec, bool save);

#endif
