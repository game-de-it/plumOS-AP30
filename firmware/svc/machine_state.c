/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include "audio.h"
#include "cart_save.h"
#include "hifi_proto.h"
#include "machine_state.h"

static struct state_stream stream(enum state_op op, size_t length)
{
    return (struct state_stream){(void *)HP_OUT_BASE, length, op, true};
}

const char *state_file(const char *prefix, uint32_t rom_id, state_codec codec, bool save)
{
    /* The game owns this ring. Stop I2S before borrowing it for an atomic, checked load. */
    if (audio.on && (audio.ring != HP_OUT_BASE || audio.ring_size != HP_OUT_SIZE))
        return "State buffer is unavailable";
    audio_pause(1);
    struct state_stream out = stream(STATE_SAVE, HP_OUT_SIZE);
    codec(&out);
    size_t size = HP_OUT_SIZE - out.left;
    const char *note = "State buffer is unavailable";
    if (out.ok && size) {
        struct cart_save file = {
            .prefix = prefix, .rom_crc = rom_id, .magic = 0x32545341u,
            .ram = {{(void *)HP_OUT_BASE, size}},
        };
        if (save) {
            note = cart_save_store(&file) ? "State saved" : "State save failed";
        } else {
            cart_save_load(&file, 0);
            note = "No valid state on SD";
            if (file.loaded) {
                struct state_stream check = stream(STATE_CHECK, size);
                codec(&check);
                if (check.ok && !check.left) {
                    struct state_stream load = stream(STATE_LOAD, size);
                    codec(&load);
                    note = load.ok && !load.left ? NULL : "State load failed";
                } else {
                    note = "State format is incompatible";
                }
            }
        }
    }
    memset((void *)HP_OUT_BASE, 0, HP_OUT_SIZE);
    audio_pause(0);
    return note;
}
