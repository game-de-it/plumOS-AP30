/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include "ff.h"
#include "state_probe.h"
#include "text.h"
#include "emmc.h"

#define BASIS 2166136261u

void state_probe_hash(uint32_t *hash, const void *data, unsigned size)
{
    const uint8_t *bytes = data;
    uint32_t h = *hash;
    while (size--)
        h = (h ^ *bytes++) * 16777619u;
    *hash = h;
}

void state_probe_pcm(struct state_probe *probe, const int16_t *pcm, unsigned count)
{
    if (probe->phase == 1 || probe->phase == 2) {
        state_probe_hash(&probe->audio, pcm, count * sizeof *pcm);
        for (unsigned i = 0; i < count; i++)
            if (pcm[i]) {
                probe->audible++;
                break;
            }
    }
}

static void remove_test_files(const char *prefix, uint32_t id)
{
    FATFS sd;
    if (f_mount(&sd, "1:", 1) == FR_OK) {
        char path[32];
        for (unsigned slot = 0; slot < 2; slot++) {
            ksnprintf(path, sizeof path, "1:/ROMS/%s%08x.%u", prefix, id, slot);
            f_unlink(path);
        }
    }
    f_mount(NULL, "1:", 0);
}

bool state_probe_step(struct state_probe *probe, const char *prefix, uint32_t id, state_codec codec,
                      uint32_t *frame, uint32_t checkpoint)
{
    if (!probe->phase && *frame == checkpoint) {
        const char *note = state_file(prefix, id, codec, true);
        dlog("state probe %s %08x: save %s", prefix, id, note);
        probe->video = probe->audio = BASIS;
        probe->phase = !strcmp(note, "State saved") ? 1 : 3;
        return true;
    }
    if (*frame == checkpoint + STATE_PROBE_FRAMES && probe->phase == 1) {
        probe->expected_video = probe->video;
        probe->expected_audio = probe->audio;
        const char *note = state_file(prefix, id, codec, false);
        if (note) {
            dlog("state probe %s %08x: load failed (%s)", prefix, id, note);
            probe->phase = 3;
            remove_test_files(prefix, id);
        } else {
            probe->video = probe->audio = BASIS;
            probe->audible = 0;
            probe->phase = 2;
            *frame = checkpoint;
        }
        return true;
    }
    if (*frame == checkpoint + STATE_PROBE_FRAMES && probe->phase == 2) {
        dlog("state probe %s %08x: %s video %08x/%08x PCM %08x/%08x, signal %u frames", prefix, id,
             probe->expected_video == probe->video && probe->expected_audio == probe->audio ? "PASS" : "FAIL",
             probe->expected_video, probe->video, probe->expected_audio, probe->audio, probe->audible);
        probe->phase = 3;
        remove_test_files(prefix, id);
        return true;
    }
    return false;
}
