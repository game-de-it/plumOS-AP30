/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include "machine_state.h"

/* A value used by CHECK is a temporary, so it is safe to decode into it. */
void state_value(struct state_stream *state, void *value, size_t size)
{
    void *data = state_space(state, size);
    if (data && size) {
        if (state->op == STATE_SAVE)
            memcpy(data, value, size);
        else
            memcpy(value, data, size);
    }
}

void state_bytes(struct state_stream *state, void *value, size_t size)
{
    if (state->op == STATE_CHECK)
        state_space(state, size);
    else
        state_value(state, value, size);
}
