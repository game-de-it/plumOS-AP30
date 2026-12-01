/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors */
#include <stdio.h>
#include "gg.h"
#include "shared.h"

static uint16_t first_pixel;
static bool received;

static void receive_line(unsigned row, const uint8_t *indices, const uint16_t *palette)
{
    if (row == 0) {
        first_pixel = palette[indices[0] & 31];
        received = true;
    }
}

int main(void)
{
    static const uint8_t rom[GG_BANK_BYTES];
    static const uint8_t *const banks[] = {rom};
    static const struct { uint16_t cram, rgb565; } colors[] = {
        {0x000, 0x0000}, {0x00f, 0xf800}, {0x0f0, 0x07e0},
        {0xf00, 0x001f}, {0xfff, 0xffff}, {0x492, 0x24c8},
    };
    if (!gg_init(banks, 1, 0, true, receive_line))
        return 1;

    bool failed = false;
    for (unsigned i = 0; i < sizeof colors / sizeof *colors; i++) {
        gg_vdp_write(1, 2 * 16); /* CRAM color 16 is the default backdrop. */
        gg_vdp_write(1, 0xc0);
        gg_vdp_write(0, colors[i].cram & 255);
        gg_vdp_write(0, colors[i].cram >> 8);
        received = false;
        const int16_t *pcm;
        gg_frame(0, &pcm);
        if (!received || first_pixel != colors[i].rgb565) {
            fprintf(stderr, "CRAM %03x: received %04x (row received: %d), expected %04x\n",
                    colors[i].cram, first_pixel, received, colors[i].rgb565);
            failed = true;
        }
    }
    if (!failed)
        puts("ggcolortest: RGB565 backdrop colors match");
    return failed;
}
