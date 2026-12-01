/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include "live.h"
#include "usb.h"

struct nes_live_stats nes_live_stats = { .magic = 0x4e45534c, .version = 1 };
static bool stop_requested;

static const uint8_t device[] = {
    18, 1, 0x00, 0x02, 0, 0, 0, 64,
    0x07, 0x22, 0x31, 0xa9, 0x00, 0x01, 0, 0, 0, 1,
};
static const uint8_t configuration[] = {
    9, 2, 18, 0, 1, 1, 0, 0x80, 50,
    9, 4, 0, 0, 0, 0xff, 0, 0, 0,
};

static int setup(const uint8_t *request, uint8_t *reply)
{
    if (request[2] || request[3] || request[4] || request[5])
        return -1;
    if (request[0] == 0xa1 && request[1] == 0x60) {
        memcpy(reply, &nes_live_stats, sizeof nes_live_stats);
        return sizeof nes_live_stats;
    }
    if (request[0] == 0x21 && request[1] == 0x61 && !request[6] && !request[7]) {
        stop_requested = true;
        return 0;
    }
    return -1;
}

static void discard(const uint8_t *request, const uint8_t *data, uint32_t size)
{
    (void)request;
    (void)data;
    (void)size;
}

void nes_live_start(void)
{
    static const struct usb_class monitor = {
        .dev = device, .cfg = configuration, .cfg_len = sizeof configuration,
        .full_speed = 1, .keep_audio_pins = 1, .setup = setup, .setup_out = discard,
    };
    usb_start_class(&monitor);
}

bool nes_live_stop_requested(void)
{
    return stop_requested;
}
