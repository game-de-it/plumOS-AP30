/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef AP30_GG_H
#define AP30_GG_H

#include <stdbool.h>
#include <stdint.h>

#define GG_SCREEN_W 160u
#define GG_SCREEN_H 144u
#define GG_BANK_BYTES 16384u
#define GG_MAX_BANKS 32u
#define GG_SRAM_BYTES 32768u
#define GG_CPU_HZ 3579545u
#define GG_FRAME_CYCLES (228u * 262u)
#define GG_SAMPLE_RATE 44100u
#define GG_FRAME_SAMPLES ((GG_FRAME_CYCLES * GG_SAMPLE_RATE) / GG_CPU_HZ + 1u)

enum {
    GG_UP=1, GG_DOWN=2, GG_LEFT=4, GG_RIGHT=8, GG_1=16, GG_2=32, GG_START=64,
};

typedef void (*gg_draw_line_fn)(unsigned row, const uint8_t *indices, const uint16_t *palette);

/* Cartridge memory remains owned by the caller. Each bank is 16 KiB. */
bool gg_init(const uint8_t *const *rom, unsigned banks, uint32_t checksum, bool domestic, gg_draw_line_fn draw);
unsigned gg_frame(unsigned keys, const int16_t **pcm);
uint8_t *gg_sram(void);
bool gg_sram_changed(void);
struct state_stream;
void gg_state(struct state_stream *state);

void gg_render_line(unsigned row, const uint8_t *indices, const uint16_t *palette);
int z80_get_elapsed_cycles(void);
void z80_set_irq_line(int line, int state);
uint8_t z80_read_unmapped(void);

#endif
