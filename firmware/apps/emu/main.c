/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors */
/* The Game Boy / Game Boy Color emulator on the device (ADR 0009), first step: a ROM from the
 * card's /ROMS folder, the picture scaled 1.5 times to 240 x 216 in the middle of the panel,
 * the eight keys, timings in the development log, the save file, the sound as an option.
 *
 * Keys: the D-pad, A, B, Start, Select as on a Game Boy; the wheel push opens a menu (back to
 * the game, the picture's size: fit, fill, 1:1, save now, start again, leave); the wheel is the
 * volume when the build has the sound.
 *
 * Two files next to the ROM: NAME.sav, the cartridge's own save memory (what the game's "save"
 * writes, the file other emulators read), and NAME.state, the whole machine as it stood when
 * the game was left or "Save now" was chosen. A game with a state starts from it: the player
 * goes on exactly where he was, each game from its own place. */
#include "audio.h"
#include "dac.h"
#include "volume.h"

#include <string.h>
#include "board_ap30.h"
#include "devapp.h"
#include "emmc.h"
#include "fat.h"
#include "rom_key.h"
#include "ff.h"
#include "game_menu.h"
#include "cart_save.h"
#include "machine_state.h"
#include "gbe.h"
#include "scale.h"
#include "lcd.h"
#include "sd.h"
#include "settings.h"
#include "shim.h"
#include "svcport.h"
#include "text.h"

#ifndef BUILD_ID
#define BUILD_ID "dev"
#endif
#ifndef EMU_BACK
#define EMU_BACK 0
#endif
#ifndef EMU_FRAMES
#define EMU_FRAMES 0            /* > 0 (tests): run this many frames with scripted keys, then leave */
#endif
#ifndef EMU_SHOT_FRAME
#define EMU_SHOT_FRAME 900      /* tests: the frame kept and written to /AP30/emushot.bin */
#endif

#ifndef EMU_BENCH
#define EMU_BENCH 0
#endif

#ifndef EMU_WAIT
#define EMU_WAIT 0              /* 1 (comparison): core A's RAMs with the extra response cycle */
#endif
#ifndef EMU_MODE
#define EMU_MODE 0              /* the picture's size at start: 0 fit, 1 fill, 2 1:1 */
#endif
#ifndef EMU_PROFILE
#define EMU_PROFILE 0           /* tests, every frame drawn: 1 = lines dropped, 2 = scaled but not sent,
                                 * 3 = scaled and sent */
#endif

#ifndef EMU_SOUND
#define EMU_SOUND 0             /* 1: the game's sound is computed and sent to the audio output */
#endif

/* A GB/CGB video frame is 70,224 dots at 4,194,304 Hz. */
#define GB_DOTS_PER_FRAME 70224u
#define GB_DOT_HZ 4194304u
#define FRAME_PERIOD ((uint64_t)GB_DOTS_PER_FRAME * 1000000u)
#define FRAME_US ((uint32_t)(FRAME_PERIOD / GB_DOT_HZ))
#define FRAME_US_REMAINDER ((uint32_t)(FRAME_PERIOD % GB_DOT_HZ))

static struct fat_file romf;
static struct fat_cursor romc;
static char rom_name[FAT_NAME_MAX];

#if EMU_BENCH
extern uint32_t gbe_profile_ppu, gbe_profile_rgb, gbe_profile_lcd;
void gbe_profile_sample(void);
unsigned gbe_profile_top(unsigned *pc);
static uint32_t rom_read_ticks;
#endif

static int rom_read(uint32_t off, void *buf, uint32_t n)
{
    uint8_t *b = buf;
    if (off >= romf.size) {
        for (uint32_t i = 0; i < n; i++)
            b[i] = 0xff;
        return 0;
    }
    uint32_t k = romf.size - off < n ? romf.size - off : n;
    for (uint32_t i = k; i < n; i++)
        b[i] = 0xff;
#if EMU_BENCH
    uint32_t start = timer24();
#endif
    int read = fat_pread(&romf, &romc, off, buf, k);
#if EMU_BENCH
    rom_read_ticks += timer24() - start;
#endif
    return read == (int)k ? 0 : -1;
}

/* ---- the picture: three sizes, chosen while playing (the wheel, for now) ----
 * fit: 240 x 216 (1.5 times, the whole picture with its proportions); fill: the whole panel,
 * 296 x 240 (slightly stretched; the bezel's round corners hide a little); 1:1: 160 x 144.
 * Nearest neighbour: emu/scale.c widens each line; a table says how many output rows each
 * source line gives. */
enum { MODE_FIT, MODE_FILL, MODE_NATIVE, MODE_COUNT };
static const struct { uint16_t w, h; const char *name; } modes[MODE_COUNT] = {
    { 240, 216, "fit" }, { LCD_W, LCD_H, "fill" }, { GBE_W, GBE_H_, "1:1" },
};
static int mode = MODE_FIT, out_w, out_h, out_x, out_y;
static uint8_t rowrep[GBE_H_];
#if LCD_DMA
/* Contiguous strips let one DMA descriptor cover many rows and reduce the number
 * of LCD window commands. Fill one strip while the other is being transferred. */
#define STRIP_PIXELS 4096
#define FILL_BATCH 8
static uint16_t lines[2][STRIP_PIXELS] __attribute__((aligned(4)));
static const uint16_t *fill_rows[2 * FILL_BATCH];
static int set, nrows, row_y, nlines;
#else
static uint16_t out[LCD_W] __attribute__((aligned(4)));
#endif
#if EMU_FRAMES
/* (with the sound and the DMA's line sets the test build has no room for a whole picture) */
#define SHOT_ROWS (EMU_SOUND && LCD_DMA ? 1 : GBE_H_)
static uint16_t shotbuf[SHOT_ROWS][GBE_W];
static int shot_now;
static uint32_t pic_hash = 2166136261u;
#endif

static void set_mode(int m)
{
    mode = m;
    out_w = modes[m].w;
    out_h = modes[m].h;
    out_x = (LCD_W - out_w) / 2;
    out_y = (LCD_H - out_h) / 2;
    scale_set(out_w);
    for (int y = 0; y < GBE_H_; y++)
        rowrep[y] = (uint8_t)((y + 1) * out_h / GBE_H_ - y * out_h / GBE_H_);
    lcd_fill(0, 0, LCD_W, LCD_H, 0);
}

#if STATE_TEST
#include "state_probe.h"
static struct state_probe state_test;
#endif

static void on_line(const uint16_t *px, int y)
{
#if STATE_TEST
    if (state_test.phase == 1 || state_test.phase == 2)
        state_probe_hash(&state_test.video, px, GBE_W * 2);
#endif
#if EMU_FRAMES
    if (EMU_PROFILE == 1)                       /* every frame is drawn: the run's pictures as one number */
        for (int x = 0; x < GBE_W; x++)
            pic_hash = (pic_hash ^ px[x]) * 16777619u;
#endif
    if (EMU_PROFILE == 1)
        return;
#if EMU_FRAMES
    if (shot_now && y < SHOT_ROWS)
        for (int x = 0; x < GBE_W; x++)
            shotbuf[y][x] = px[x];
#endif
#if LCD_DMA
    if (y == 0) {
        nlines = nrows = 0;
        row_y = out_y;
    }
    int repeat = rowrep[y];
    if (mode == MODE_FILL) {
        uint16_t *line = lines[set] + nlines++ * LCD_W;
        scale_line(line, px);
        for (int r = 0; r < repeat; r++)
            fill_rows[nrows++] = line;
        if (nlines == FILL_BATCH || y == GBE_H_ - 1) {
            if (EMU_PROFILE != 2)
                lcd_blit_rows(out_x, row_y, out_w, fill_rows, nrows);
            row_y += nrows;
            nlines = nrows = 0;
            set ^= 1;
        }
        return;
    }
    if ((nrows + repeat) * out_w > STRIP_PIXELS) {
        if (EMU_PROFILE != 2)
            lcd_blit(out_x, row_y, out_w, nrows, lines[set]);
        row_y += nrows;
        nrows = 0;
        set ^= 1;
    }
    uint16_t *line = lines[set] + nrows * out_w;
    scale_line(line, px);
    if (repeat == 2)
        memcpy(line + out_w, line, (size_t)out_w * sizeof *line);
    nrows += repeat;
    if (y == GBE_H_ - 1) {
        if (EMU_PROFILE != 2)
            lcd_blit(out_x, row_y, out_w, nrows, lines[set]);
        set ^= 1;
    }
    return;
#else
    if (y == 0)
        lcd_window(out_x, out_y, out_x + out_w - 1, out_y + out_h - 1);
    scale_line_swapped(out, px);                /* high byte first, the order of the bus */
    if (EMU_PROFILE != 2)
        for (int r = rowrep[y]; r; r--)
            lcd_bytes((const uint8_t *)out, (uint32_t)out_w * 2);
#endif
}

/* ---- the first ROM of /ROMS on the card (a file chooser comes with the player's screen) ---- */
struct pick {
    const char *want;           /* a name to find, or 0: the first .gb / .gbc */
    struct fat_dirent e;
    int found;
};

static int ends_with(const char *s, const char *ext)
{
    int n = 0, m = 0;
    while (s[n])
        n++;
    while (ext[m])
        m++;
    if (n < m)
        return 0;
    for (int i = 0; i < m; i++) {
        char c = s[n - m + i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c != ext[i])
            return 0;
    }
    return 1;
}

static int same_name(const char *a, const char *b)
{
    for (;; a++, b++) {
        char x = *a >= 'a' && *a <= 'z' ? (char)(*a - 32) : *a, y = *b >= 'a' && *b <= 'z' ? (char)(*b - 32) : *b;
        if (x != y)
            return 0;
        if (!x)
            return 1;
    }
}

static int pick_cb(const struct fat_dirent *e, void *ctx)
{
    struct pick *p = ctx;
    struct rom_key key;
    if (rom_key_parse(p->want, &key)) {
        if (key.folder != 'R' || e->cluster != key.cluster || e->size != key.size ||
            (e->attr & FAT_ATTR_DIR) || !(ends_with(e->name, ".gbc") || ends_with(e->name, ".gb")))
            return 0;
    } else if (p->want ? !same_name(e->name, p->want) : (e->attr & FAT_ATTR_DIR) ||
                        !(ends_with(e->name, ".gbc") || ends_with(e->name, ".gb"))) {
        return 0;
    }
    p->e = *e;
    p->found = 1;
    return 1;
}

static int from_player;         /* started with a ROM's name: the player's Games list */

static int find_rom(void)
{
    struct pick p = {0};
    struct fat_dir d;

    fat_root(FAT_VOL_SD, &d);
    p.want = "ROMS";
    p.found = 0;
    if (fat_list(&d, pick_cb, &p) < 0 || !p.found || !(p.e.attr & FAT_ATTR_DIR))
        return -1;
    fat_dir_of(&p.e, &d);
    from_player = BOOT_BLOCK->magic == BOOT_MAGIC && BOOT_BLOCK->arg[0];
    p.want = from_player ? BOOT_BLOCK->arg : 0;
#ifdef EMU_ROM
    if (!from_player)
        p.want = EMU_ROM;                       /* tests: this file of /ROMS */
#endif
    p.found = 0;
    if (fat_list(&d, pick_cb, &p) < 0 || !p.found)
        return -2;
    fat_file_of(&p.e, &romf);
    for (unsigned i = 0; i < sizeof rom_name; i++)
        rom_name[i] = p.e.name[i];
    return 0;
}

/* ---- the cartridge's save RAM: a .sav file next to the ROM, written with FatFs ---- */
static FATFS sdfs;
static char sav_path[FAT_NAME_MAX + 16], sta_path[FAT_NAME_MAX + 16];
static int sd_mounted = -1, sav_ready;
#if EMU_BENCH
static int benchmark_state_loaded;
#endif

static void sav_name(char *path, const char *ext)
{
    int n = ksnprintf(path, sizeof sav_path, "1:/ROMS/%s", rom_name), dot = -1;
    for (int i = n - 1; i > 8; i--)
        if (path[i] == '.') {
            dot = i;
            break;
        }
    ksnprintf(path + (dot > 0 ? dot : n), 9, "%s", ext);
}

static void sav_load(void)
{
    static FIL f;
    uint32_t size;
    uint8_t *ram = gbe_sram(&size);
    UINT br = 0;

    if (sd_mounted < 0) {
        sav_name(sav_path, ".sav");
        sav_name(sta_path, EMU_FRAMES && !EMU_BENCH ? ".tstate" : ".state");   /* (a test run leaves the player's alone) */
        sd_mounted = !f_mount(&sdfs, "1:", 1);
    }
    sav_ready = size && sd_mounted;
    if (!sav_ready)
        return;
    FRESULT r = f_open(&f, sav_path, FA_READ);
    if (!r) {
        f_read(&f, ram, size, &br);
        f_close(&f);
    }
    gbe_sram_changed();
    dlog("emu: save file %s: %s (%u of %u bytes)", sav_path, r ? "none yet" : "loaded", (unsigned)br, size);
}

static int sav_store(void)
{
    static FIL f;
    uint32_t size;
    uint8_t *ram = gbe_sram(&size);
    UINT bw = 0;

    if (!sav_ready)
        return -1;
    FRESULT r = f_open(&f, sav_path, FA_WRITE | FA_CREATE_ALWAYS);
    if (!r) {
        r = f_write(&f, ram, size, &bw);
        FRESULT c = f_close(&f);
        r = r ? r : c;
    }
    fat_forget();                               /* the FAT changed under the reader's cache */
    romc.index = romc.cluster = 0;
    return r || bw != size ? -2 : 0;
}

/* ---- the whole machine: a .state file next to the ROM ---- */
static int sta_write(void *f, void *buf, uint32_t n)
{
    UINT bw = 0;
    return f_write(f, buf, n, &bw) || bw != n ? -1 : 0;
}

static int sta_read(void *f, void *buf, uint32_t n)
{
    UINT br = 0;
    return f_read(f, buf, n, &br) || br != n ? -1 : 0;
}

/* 0: the game goes on from its state; 1: there is none (or not one of this game and build);
 * -2: a damaged one, and the machine with it: start the game again */
static int sta_load(void)
{
    static FIL f;

    if (sd_mounted <= 0)
        return 1;
    FRESULT r = f_open(&f, sta_path, FA_READ);
    int e = 1;
    if (!r) {
        e = gbe_state_load(sta_read, &f);
        f_close(&f);
    }
    dlog("emu: state file %s: %s", sta_path, r ? "none yet" : !e ? "loaded" : e == -1 ? "not this game's or this build's" :
         "DAMAGED");
#if EMU_BENCH
    benchmark_state_loaded = !r && !e;
#endif
    return e == -1 ? 1 : e;
}

/* A state cut short would be refused at the next start, but it is not left on the card */
static int sta_store(void)
{
    static FIL f;

    if (sd_mounted <= 0)
        return -1;
    uint32_t t0 = millis();
    FRESULT r = f_open(&f, sta_path, FA_WRITE | FA_CREATE_ALWAYS);
    if (!r) {
        r = gbe_state_save(sta_write, &f) ? FR_DISK_ERR : FR_OK;
        FRESULT c = f_close(&f);
        r = r ? r : c;
        if (r)
            f_unlink(sta_path);
    }
    fat_forget();
    romc.index = romc.cluster = 0;
    dlog("emu: state written: %d, %u ms", r, millis() - t0);
    return r ? -2 : 0;
}

/* The native 44.1 kHz DAC and the video timer use the same nominal time base.
 * Carry the fractional samples forward and synthesize every sample once. */
#if EMU_SOUND
#define SND_FRAME (GBE_AUDIO_FRAMES * 4u)
#define SND_AHEAD (3 * SND_FRAME)
#define SND_REMAINDER (GB_DOTS_PER_FRAME * GBE_RATE % GB_DOT_HZ)
_Static_assert(GB_DOTS_PER_FRAME * GBE_RATE / GB_DOT_HZ == GBE_AUDIO_FRAMES,
               "GBE_AUDIO_FRAMES must match the GB video frame period");
static uint32_t snd_buf[GBE_AUDIO_FRAMES + 1];
static uint32_t snd_us, snd_aligns, snd_fraction;
#if EMU_FRAMES && !EMU_BENCH
static uint32_t snd_hash = 2166136261u;
#endif
static int32_t snd_min, snd_max;
static int snd_on;

static void snd_resume(void)
{
    if (snd_on)                                 /* a frame more: the first one is written when it has
                                                 * been run, and the distance is counted then */
        audio_stream_align(SND_AHEAD + SND_FRAME);
}

/* The wheel: the same volume as the music's, kept in the settings when the game is left */
static void snd_volume(int steps)
{
    int v = (int)settings.volume + steps;
    settings.volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    if (snd_on)
        audio_volume((uint8_t)volume_att(settings.volume), 0);
}

static void snd_start(void)
{
#ifdef EMU_DAC_AP30
    dac = &dac_ap30;
#endif
    audio_ring_direct(1);
    int r = audio_start(GBE_RATE, 1);
    snd_on = audio.on;
    dlog("emu: sound: audio start %d, ring %x + %u, output stage '%s', volume %u", r, audio.ring, audio.ring_size,
         dac->name, settings.volume);
    snd_volume(0);
    snd_resume();
    snd_min = 0x7fffffff;
    snd_max = -0x7fffffff;
}

/* Before anything that holds the game (the menu, a save): silence all around the ring */
static void snd_hush(void)
{
    if (snd_on)
        audio_zero_ahead(audio.ring_size - 8 * SND_FRAME);
}

static void snd_frame(void)
{
    uint32_t t0 = ticks();
    snd_fraction += SND_REMAINDER;
    unsigned n = GBE_AUDIO_FRAMES + snd_fraction / GB_DOT_HZ;
    snd_fraction %= GB_DOT_HZ;
    gbe_audio_samples((int16_t *)snd_buf, n);
#if STATE_TEST
    state_probe_pcm(&state_test, (const int16_t *)snd_buf, 2 * n);
#endif
    if (!snd_on)
        return;
#if EMU_FRAMES && !EMU_BENCH
    for (unsigned i = 0; i < n; i++) {    /* as ap30-gb --sound counts: left, then right */
        snd_hash = (snd_hash ^ (snd_buf[i] & 0xffff)) * 16777619u;
        snd_hash = (snd_hash ^ (snd_buf[i] >> 16)) * 16777619u;
    }
#endif
    audio_update();
    audio_rebase();
    int32_t fill = audio_fill();
    if (fill <= 0 || fill > (int32_t)(8 * SND_FRAME)) {     /* lost each other: start again */
        snd_resume();
        snd_aligns++;
        fill = (int32_t)SND_AHEAD;
    }
    if (fill < snd_min)
        snd_min = fill;
    if (fill > snd_max)
        snd_max = fill;
    audio_write(snd_buf, (uint32_t)n * 4);
    audio_zero_ahead(2 * SND_FRAME);
    snd_us += ticks() - t0;
}
#else
static void snd_start(void) {}
static void snd_volume(int steps) { (void)steps; }
static void snd_resume(void) {}
static void snd_hush(void) {}
static void snd_frame(void) {}
#endif

/* The keys are one voltage on a ladder, and it takes a moment to travel: pressing Right (the
 * lowest) passes through every other key's band on the way down, letting go passes through
 * them on the way up. A band counts once it is read on two frames in a row; until then the
 * key before stays. (Found by the user's first game: keys firing that nobody pressed.) */
static int ladder_now(void)
{
    static int cur = KEY_NONE, cand = KEY_NONE;
    int k = key_ladder(adc_read(ADC_KEYS));
    if (k == cand && k != KEY_GAP)
        cur = k;
    cand = k;
    return cur;
}

/* The wheel's two lines must be looked at much more often than once a frame, or its steps are
 * missed (the user: "I could not adjust the sound level"): every millisecond, from the tick */
static volatile int wheel_turned;

static void wheel_tick(void)
{
#if EMU_BENCH
    gbe_profile_sample();
#endif
    wheel_turned += wheel_steps();
}

static int wheel_take(void)
{
    __asm volatile ("cpsid i");
    int n = wheel_turned;
    wheel_turned = 0;
    __asm volatile ("cpsie i");
    return n;
}

static uint8_t keys_now(void)
{
    switch (ladder_now()) {
    case KEY_RIGHT:  return GBE_RIGHT;
    case KEY_LEFT:   return GBE_LEFT;
    case KEY_UP:     return GBE_UP;
    case KEY_DOWN:   return GBE_DOWN;
    case KEY_A:      return GBE_A;
    case KEY_B:      return GBE_B;
    case KEY_START:  return GBE_START;
    case KEY_SELECT: return GBE_SELECT;
    }
    return 0;
}

#if EMU_FRAMES
static int menu_key(void)
{
    static const char *script = "DAAADAUUA";  /* cycle picture modes, save, resume */
    mdelay(100);
    switch (*script ? *script++ : 'B') {
    case 'U': return KEY_UP;
    case 'D': return KEY_DOWN;
    case 'A': return KEY_A;
    default: return KEY_B;
    }
}
#endif

static int start_game(int with_state);

static const char *menu_picture(bool change)
{
    if (change) {
        set_mode((mode + 1) % MODE_COUNT);
        settings.emu_mode = (uint8_t)mode;
    }
    return modes[mode].name;
}

static int snapshot_transfer(void *context, void *data, uint32_t size)
{
    struct state_stream *state = context;
    state_value(state, data, size);
    return state->ok ? 0 : -1;
}

static void snapshot(struct state_stream *state)
{
    int error;
#if EMU_SOUND
    state_bytes(state, &snd_fraction, sizeof snd_fraction);
#endif
    if (state->op == STATE_SAVE)
        error = gbe_state_save(snapshot_transfer, state);
    else if (state->op == STATE_CHECK)
        error = gbe_state_check(snapshot_transfer, state);
    else
        error = gbe_state_load(snapshot_transfer, state);
    if (error)
        state->ok = false;
}

static bool snapshot_id(uint32_t *id)
{
    static bool ready;
    static uint32_t crc;
    if (!ready) {
        struct fat_cursor cursor = {0};
        uint8_t block[512];
        crc = UINT32_MAX;
        for (uint32_t pos = 0; pos < romf.size;) {
            uint32_t size = romf.size - pos;
            if (size > sizeof block)
                size = sizeof block;
            if (fat_pread(&romf, &cursor, pos, block, size) != (int)size)
                return false;
            crc = cart_crc32_update(crc, block, size);
            pos += size;
            wdt_kick();
        }
        ready = true;
    }
    *id = ~crc;
    return true;
}

static const char *menu_action(enum game_action action)
{
    if (action == GAME_SAVE_STATE || action == GAME_LOAD_STATE) {
        uint32_t id;
        if (!snapshot_id(&id))
            return "Cannot read cartridge";
        const char *note = state_file("GBS", id, snapshot, action == GAME_SAVE_STATE);
        sd_mounted = !f_mount(&sdfs, "1:", 1);
        uint32_t ram_size;
        gbe_sram(&ram_size);
        sav_ready = ram_size && sd_mounted;
        fat_forget();
        romc.index = romc.cluster = 0;
        return note;
    }
    if (action == GAME_SAVE) {
        int r = sav_store(), t = sta_store();
        dlog("emu: menu: save now: %d, state %d", r, t);
        return r == -2 || t ? "Save failed: card error" : "Saved: the game starts from here";
    }
    if (action == GAME_RESTART) {
        int error = start_game(0);
        dlog("emu: menu: start again: %d", error);
        if (error)
            return "Restart failed: ROM read error";
    }
    return NULL;
}

#if EMU_FRAMES
/* The scripted keys of the test: Start at frame 1000, then A now and then */
static uint8_t keys_script(uint32_t f)
{
#if STATE_TEST
    if ((f >= 70 && f < 76) || (f >= 130 && f < 136))
        return GBE_START;
    if ((f >= 180 && f < 186) || (f >= 230 && f < 236) || (f >= 320 && f % 18 < 4))
        return GBE_A;
    return f >= 280 && f % 60 < 30 ? GBE_RIGHT : 0;
#else
    static const uint16_t a_at[] = { 1300, 1500, 1800, 2100, 2400 };
    if (f >= 1000 && f <= 1010)
        return GBE_START;
    for (unsigned i = 0; i < sizeof a_at / sizeof a_at[0]; i++)
        if (f >= a_at[i] && f <= a_at[i] + 10u)
            return GBE_A;
    return 0;
#endif
}
#endif

/* The game from its state when it has one and with_state says so, else from its beginning with
 * the cartridge's save memory, as a console switched on. 0, or gbe_start()'s error. */
static int start_game(int with_state)
{
    static const struct gbe_host host = { rom_read, on_line };

    for (;;) {
        int e = gbe_start(&host);
        if (e)
            return e;
        sav_load();
        if (!with_state || sta_load() >= 0)
            break;
        with_state = 0;                         /* a damaged state: the machine set up again */
    }
#if EMU_PRELOAD_ROM
    uint32_t preload_started = ticks();
    int preload = gbe_preload_rom(romf.size);
    dlog("emu: preload %d banks in %u us", preload, ticks() - preload_started);
    if (preload < 0)
        return preload;
#endif
    return 0;
}

int main(void)
{

    clock_core_a_wait = EMU_WAIT;
    clock_core_target_hz = EMU_FAST_CLOCK ? 250000000 : 200000000;
    gbe_fastline = !EMU_CORE_LINES;
    dev_quiet = 1;                              /* straight to the game */
    dev_start("AP30 emulator " BUILD_ID, 1);
    dlog("emu: GRF_INTER_CON0 %08x (core A RAM wait cycle %s)", *(volatile uint32_t *)0x500100c4u,
         clock_core_a_wait ? "on" : "off");
    int sr = sd_present() ? sd_init() : -1, ms = sd.ready ? fat_mount_sd() : -1, fr = ms ? -9 : find_rom();
    dlog("emu: card %d, volume %d, rom %d: %s, %u bytes", sr, ms, fr, fr ? "-" : rom_name, fr ? 0 : romf.size);
    if (fr) {
#if EMU_BENCH
        dlog("emu: benchmark: aborted because the ROM could not be opened");
#endif
        dev_card("Games", "No game found", -1, "Put .gb or .gbc files in /ROMS");
        mdelay(3000);
        dev_end();
    }
    /* Music can leave these banks clock-gated. Enable them before the first ROM read and
     * keep core B in reset. The cache ends before the DAC's DMA ring in HIGHRAM1. */
    highram_on();
    uint32_t t0 = ticks();
    int e = start_game(!EMU_FRAMES || EMU_BENCH);            /* (a test run is the same run every time) */
    dlog("emu: start %d in %u us: '%s', %s", e, ticks() - t0, e ? "-" : gbe_title(),
         e ? "-" : gbe_is_color() ? "Game Boy Color" : "Game Boy");
    if (e) {
#if EMU_BENCH
        dlog("emu: benchmark: aborted because the emulator could not start");
#endif
        dev_card("Games", "This game cannot be run", -1, rom_name);
        mdelay(3000);
        dev_end();
    }
#if EMU_BENCH
    if (!benchmark_state_loaded) {
        dlog("emu: benchmark: aborted because the required save state could not be loaded");
        dev_end();
    }
#endif
    int se = settings_load();                   /* the picture's size is the user's choice */
    dlog("emu: settings %d, picture %u", se, settings.emu_mode);
    set_mode(se || EMU_BENCH ? EMU_MODE : settings.emu_mode);
    tick_hook = wheel_tick;

    uint32_t frame_fraction = 0, frame = 0, drawn = 0, t_emu = 0, t_draw = 0, next = ticks(), late_max = 0, t_run = millis();
    uint32_t win_emu = 0, win_draw = 0, win_drawn = 0, win_t = millis();
#if !EMU_FRAMES
    struct game_menu_button menu_button = {0};
#endif
    uint32_t sav_dirty_t = 0, sav_writes = 0;
#if EMU_BENCH
    uint32_t missed_deadlines = 0, lcd_wait = lcd_dma.wait_us;
    rom_read_ticks = 0;
#endif
    int sav_dirty = 0;
    int skip = 0;
#if STATE_TEST
    uint32_t probe_id;
    bool probe_ready = snapshot_id(&probe_id);
#endif
    for (;;) {
#if STATE_TEST
        if (probe_ready && state_probe_step(&state_test, "GBT", probe_id, snapshot, &frame, 410)) {
            sd_mounted = !f_mount(&sdfs, "1:", 1);
            snd_resume();
            next = ticks();
        }
#endif
        uint8_t keys = keys_now();
#if EMU_FRAMES
        keys = EMU_BENCH ? (frame / 90 % 2 ? GBE_LEFT : GBE_RIGHT) : keys | keys_script(frame);
        shot_now = frame == EMU_SHOT_FRAME;
        if (frame >= EMU_FRAMES)
            break;
#endif
        int turned = wheel_take();
        if (turned)
            snd_volume(turned);
#if EMU_FRAMES
        bool want_menu = !STATE_TEST && !EMU_BENCH && frame == 300;
#else
        bool want_menu = game_menu_pressed(&menu_button);
#endif
        if (want_menu) {
            const struct game_menu pause = { gbe_title(), UI_GB, menu_picture, menu_action };
#if EMU_FRAMES
            enum game_action action = game_menu_run(&pause, menu_key);
#else
            enum game_action action = game_menu_run(&pause, NULL);
#endif
            if (action == GAME_LEAVE)
                break;
            if (action == GAME_LOAD_STATE)
                sav_dirty = 0;
            set_mode(mode);
            snd_resume();
            keys = 0;                           /* the menu's last key stays out of the game */
            next = ticks();                     /* the game takes up where it was: no catching up */
        }

        /* a frame is drawn unless we are late; never more than 3 in a row undrawn */
        uint32_t now = ticks();
        int32_t late = (int32_t)(now - next);
        int draw = late < (int32_t)FRAME_US || skip >= 3 || EMU_PROFILE || EMU_BENCH;
#if EMU_FRAMES
        draw |= shot_now || STATE_TEST;
#endif
        uint32_t f0 = ticks();
        gbe_frame(keys, draw);
        uint32_t dt = ticks() - f0;
        if (frame == 0) {
            /* The first frame may fetch several cold ROM banks. Prepare the
             * picture before starting the audio clock and the frame schedule. */
#if EMU_BENCH
            dlog("emu: first frame ready in %u us, ROM reads %u us", dt, rom_read_ticks / 24);
#endif
            snd_start();
            lcd_backlight(1);
            next = ticks();
            win_t = t_run = millis();
        }
#if EMU_BENCH && EMU_SOUND
        unsigned audio_underruns = audio.ring_ur;
#endif
        snd_frame();
#if EMU_BENCH && EMU_SOUND
        if (audio.ring_ur != audio_underruns)
            dlog("emu: audio underrun at frame %u, core %u us, ROM reads %u us so far", frame, dt, rom_read_ticks / 24);
#endif
#if EMU_BENCH
        if (frame && ticks() - f0 > FRAME_US)
            missed_deadlines++;
#endif
        if (draw) {
            t_draw += dt;
            win_draw += dt;
            drawn++;
            win_drawn++;
            skip = 0;
        } else {
            t_emu += dt;
            win_emu += dt;
            skip++;
        }
        frame++;
        frame_fraction += FRAME_US_REMAINDER;
        next += FRAME_US + frame_fraction / GB_DOT_HZ;
        frame_fraction %= GB_DOT_HZ;
        late = (int32_t)(ticks() - next);
        if (late > (int32_t)late_max)
            late_max = (uint32_t)late;
        if (late < 0)
            while ((int32_t)(ticks() - next) < 0)       /* early: wait for the frame's time */
                ;
        else if (late > 5 * (int32_t)FRAME_US)
            next = ticks();                             /* hopelessly late: start counting again */
        /* the save RAM goes to its file once the game has left it alone for 2 s */
        if (gbe_sram_changed()) {
            sav_dirty = 1;
            sav_dirty_t = millis();
        } else if (!EMU_BENCH && sav_dirty && millis() - sav_dirty_t > 2000) {
            sav_dirty = 0;
            snd_hush();
            if (!sav_store())
                sav_writes++;
            sta_store();                        /* or a start from an older state would undo the game's save */
            snd_resume();
            next = ticks();                     /* (the write took a moment: no catching up) */
        }
        wdt_kick();
        if (frame % 600 == 0) {
            uint32_t ms_ = millis() - win_t, und = 600 - win_drawn;
            dlog("emu: frames %u-%u in %u ms (%u.%u fps), %u drawn at %u us, %u not drawn at %u us; banks %u loaded",
                 frame - 600, frame, ms_, 600000 / ms_, (6000000 / ms_) % 10, win_drawn,
                 win_drawn ? win_draw / win_drawn : 0, und, und ? win_emu / und : 0, gbe_bank_loads);
#if EMU_SOUND
            dlog("emu: sound: %u us a frame; distance %d to %d bytes; started again %u "
                 "times; underruns: ring %u, i2s %u", snd_us / 600, (int)snd_min, (int)snd_max,
                 snd_aligns, audio.ring_ur, audio.i2s_ur);
            snd_us = 0;
            snd_min = 0x7fffffff;
            snd_max = -0x7fffffff;
#endif
#if EMU_BENCH
            uint32_t ppu = gbe_profile_ppu / 24 / 600;
            uint32_t rgb = gbe_profile_rgb / 24 / 600;
            uint32_t lcd = gbe_profile_lcd / 24 / 600;
            uint32_t rom = rom_read_ticks / 24 / 600;
            uint32_t core = win_draw / 600;
            uint32_t timed = ppu + rom;
            dlog("emu: profile us/frame: CPU %u, ROM %u, raster %u, RGB %u, LCD %u (DMA wait %u)",
                 core > timed ? core - timed : 0, rom, ppu > rgb + lcd ? ppu - rgb - lcd : 0,
                 rgb, lcd, (lcd_dma.wait_us - lcd_wait) / 600);
            gbe_profile_ppu = gbe_profile_rgb = gbe_profile_lcd = rom_read_ticks = 0;
            lcd_wait = lcd_dma.wait_us;
#endif
            win_emu = win_draw = win_drawn = 0;
            win_t = millis();
        }
    }
    uint32_t total = millis() - t_run;
#if EMU_SOUND
    audio_update();
#if EMU_FRAMES && !EMU_BENCH
    dlog("emu: every PCM sample hashed: %08x", snd_hash);
#endif
    dlog("emu: sound: started again %u times; underruns: ring %u, i2s %u", snd_aligns, audio.ring_ur, audio.i2s_ur);
    audio_stop();
#endif
    dlog("emu: %u frames in %u ms: %u.%u fps; %u drawn (%u us each), %u not drawn (%u us each); worst lateness %u us",
         frame, total, frame * 1000 / (total + 1), (frame * 10000 / (total + 1)) % 10, drawn, drawn ? t_draw / drawn : 0,
         frame - drawn, frame - drawn ? t_emu / (frame - drawn) : 0, late_max);
    if (!EMU_BENCH && !STATE_TEST) {
        if (sav_dirty || gbe_sram_changed())
            if (!sav_store())
                sav_writes++;
        sta_store();                            /* where the player was: the next start is from here */
    }
#if EMU_BENCH
    dlog("emu: benchmark: %u of %u frames exceeded %u us including audio", missed_deadlines, frame, FRAME_US);
    for (unsigned i = 0; i < 10; i++) {
        unsigned pc, count = gbe_profile_top(&pc);
        if (count)
            dlog("emu: CPU samples: PC %04x (bucket %04x), %u hits", pc, pc & ~127u, count);
    }
#endif
#if STATE_TEST
    dlog("emu: benchmark: GB state test complete (%s)", gbe_is_color() ? "GBC" : "GB");
#endif
    dlog("emu: bank cache: %u loads, %u hits; save file written %u times", gbe_bank_loads, gbe_bank_hits, sav_writes);
#if EMU_FRAMES && !EMU_BENCH && !STATE_TEST
    {
        static FATFS fs;
        static FIL f;
        UINT bw;
        FRESULT r = f_mount(&fs, "0:", 1);
        if (!r)
            r = f_open(&f, "0:/AP30/emushot.bin", FA_WRITE | FA_CREATE_ALWAYS);
        if (!r) {
            r = f_write(&f, shotbuf, sizeof shotbuf, &bw);
            f_close(&f);
        }
        f_mount(0, "0:", 0);
        dlog("emu: frame %u written to /AP30/emushot.bin: %d", (unsigned)EMU_SHOT_FRAME, r);
        if (EMU_PROFILE == 1)
            dlog("emu: every line of the run hashed: %08x (%s line drawing)", pic_hash, gbe_fastline ? "our" : "the core's");
    }
#endif
    if (!se && !EMU_BENCH && !STATE_TEST)                      /* (never over a file that could not be read) */
        dlog("emu: settings saved: %d", settings_save());
    /* A game chosen in the player's list goes back to that list (a test run of EMU_FRAMES on
     * USB power ends in the loader instead, for its log, unless EMU_BACK asks for the way back) */
    if (BOOT_BLOCK->magic == BOOT_MAGIC && (!vbus() || (from_player && (!EMU_FRAMES || EMU_BACK))))
        dev_chain("main", from_player ? "games" : 0);
    dev_end();
}
