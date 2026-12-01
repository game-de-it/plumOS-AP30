/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include <strings.h>
#include "audio.h"
#include "board_ap30.h"
#include "dac.h"
#include "cart_save.h"
#include "devapp.h"
#include "fat.h"
#include "game_menu.h"
#include "gg.h"
#include "lcd.h"
#include "machine_state.h"
#include "rom_key.h"
#include "sd.h"
#include "settings.h"
#include "shim.h"
#include "text.h"
#include "volume.h"
#if STATE_TEST
#include "state_probe.h"
static struct state_probe state_test;
#endif

#define HIGH_BANKS 18u
#define FIT_W 266u
#define FIT_H LCD_H
#define STRIP_H 20u
#define STRIP_SOURCE_H (STRIP_H * GG_SCREEN_H / FIT_H)
#define FRAME_NUM (GG_FRAME_CYCLES * UINT64_C(1000000))
#define FRAME_US ((uint32_t)(FRAME_NUM / GG_CPU_HZ))
#define AUDIO_AHEAD (GG_FRAME_SAMPLES * 4u * 4u)

_Static_assert(FIT_H % STRIP_H == 0 && STRIP_SOURCE_H * FIT_H == STRIP_H * GG_SCREEN_H,
               "LCD strips must end between source rows");

extern uint8_t high_bank_mem[];
static uint32_t local_rom[(GG_MAX_BANKS - HIGH_BANKS) * GG_BANK_BYTES / 4];
static const uint8_t *rom_banks[GG_MAX_BANKS];
static uint16_t strip[2][STRIP_SOURCE_H][FIT_W] __attribute__((aligned(4)));
static const uint16_t *strip_rows[STRIP_H];
static uint8_t xmap[FIT_W];
static uint8_t row_copies[GG_SCREEN_H];
static uint32_t rom_crc, draw_us;
static unsigned output_row, strip_set, strip_source_row;
static volatile int wheel_delta;

#if !GG_BENCH_FRAMES
static struct cart_save cartridge_save;
#endif

static uint8_t *bank_buffer(unsigned bank)
{
    return bank < HIGH_BANKS ? high_bank_mem + bank * GG_BANK_BYTES :
        (uint8_t *)local_rom + (bank - HIGH_BANKS) * GG_BANK_BYTES;
}

static bool is_gg(const char *name)
{
    const char *ext = strrchr(name, '.');
    return ext && !strcasecmp(ext, ".gg");
}

struct rom_query {
    const char *name;
    bool directory, found;
    struct fat_dirent entry;
};

static int lookup(const struct fat_dirent *entry, void *arg)
{
    struct rom_query *q = arg;
    if (q->directory != !!(entry->attr & FAT_ATTR_DIR))
        return 0;
    struct rom_key key;
    if (!q->directory && rom_key_parse(q->name, &key)) {
        if (!is_gg(entry->name) || key.cluster != entry->cluster || key.size != entry->size)
            return 0;
    } else if (strcasecmp(q->name, entry->name)) {
        return 0;
    }
    q->found = true;
    q->entry = *entry;
    return 1;
}

static bool directory(struct fat_dir *dir, const char *name)
{
    struct rom_query q = {.name = name, .directory = true};
    if (fat_list(dir, lookup, &q) < 0 || !q.found)
        return false;
    fat_dir_of(&q.entry, dir);
    return true;
}

static bool open_roms(struct fat_dir *dir)
{
    fat_root(FAT_VOL_SD, dir);
    return directory(dir, "ROMS");
}

static bool find_rom(const char *name, struct fat_file *file)
{
    struct fat_dir dir;
    if (!name || !open_roms(&dir))
        return false;
    struct rom_key key;
    if (rom_key_parse(name, &key)) {
        if (key.folder == 'N' || (key.folder == 'G' && !directory(&dir, "GG")))
            return false;
    } else if (!strncasecmp(name, "GG/", 3)) {
        if (!directory(&dir, "GG"))
            return false;
        name += 3;
    } else if (!is_gg(name)) {
        return false;
    }

    struct rom_query q = {.name = name};
    if (fat_list(&dir, lookup, &q) < 0 || !q.found)
        return false;
    fat_file_of(&q.entry, file);
    return true;
}

static void draw_fit(unsigned row, const uint8_t *src, const uint16_t *palette)
{
#if STATE_TEST
    if (state_test.phase == 1 || state_test.phase == 2) {
        state_probe_hash(&state_test.video, src, GG_SCREEN_W);
        state_probe_hash(&state_test.video, palette, 32 * sizeof *palette);
    }
#endif
    unsigned at = output_row % STRIP_H;
    unsigned copies = row_copies[row];
    if (output_row >= FIT_H || strip_source_row >= STRIP_SOURCE_H || copies > STRIP_H - at)
        return;
    uint32_t start = ticks();
    uint16_t *pixels = strip[strip_set][strip_source_row++];
    for (unsigned x = 0; x < FIT_W; x++)
        pixels[x] = palette[src[xmap[x]] & 31];
    output_row += copies;
    do {
        strip_rows[at++] = pixels;
    } while (--copies);
    if (at == STRIP_H) {
        lcd_blit_rows((LCD_W - FIT_W) / 2, output_row - STRIP_H, FIT_W, strip_rows, STRIP_H);
        strip_set ^= 1;
        strip_source_row = 0;
    }
    draw_us += ticks() - start;
}

static int load_rom(const char *name)
{
    struct fat_file file;
    if (!find_rom(name, &file))
        return -1;

    unsigned header = file.size % GG_BANK_BYTES == 512 ? 512 : 0;
    unsigned bytes = file.size - header;
    if (bytes < 1024 || bytes > GG_MAX_BANKS * GG_BANK_BYTES)
        return -2;

    unsigned banks = (bytes + GG_BANK_BYTES - 1) / GG_BANK_BYTES;
    unsigned first = banks < HIGH_BANKS ? bytes : HIGH_BANKS * GG_BANK_BYTES;
    if (first > bytes)
        first = bytes;
    struct fat_cursor cursor = {0};
    if (fat_pread(&file, &cursor, header, bank_buffer(0), first) != (int)first ||
        (bytes > first && fat_pread(&file, &cursor, header + first, bank_buffer(HIGH_BANKS), bytes - first) != (int)(bytes - first)))
        return -1;

    unsigned last_size = bytes - (banks - 1) * GG_BANK_BYTES;
    memset(bank_buffer(banks - 1) + last_size, 0xff, GG_BANK_BYTES - last_size);
    uint32_t crc = cart_crc32_update(UINT32_MAX, bank_buffer(0), first);
    if (bytes > first)
        crc = cart_crc32_update(crc, bank_buffer(HIGH_BANKS), bytes - first);
    rom_crc = ~crc;
    for (unsigned bank = 0; bank < banks; bank++)
        rom_banks[bank] = bank_buffer(bank);

    static const unsigned signatures[] = {0x7ff0, 0x3ff0, 0x1ff0};
    bool domestic = false;
    for (unsigned i = 0; i < sizeof signatures / sizeof *signatures; i++) {
        unsigned at = signatures[i];
        if (at + 16 <= bytes && !memcmp(bank_buffer(0) + at, "TMR SEGA", 8)) {
            domestic = (bank_buffer(0)[at + 15] >> 4) == 5;
            break;
        }
    }
    if (!gg_init(rom_banks, banks, rom_crc, domestic, draw_fit))
        return -2;
    dlog("gg: ROM %u bytes, %u banks, CRC %08x", bytes, banks, rom_crc);
    return 0;
}

#if !GG_BENCH_FRAMES
static const char *menu_action(enum game_action action)
{
    if (action == GAME_SAVE_STATE || action == GAME_LOAD_STATE)
        return state_file("GGS", rom_crc, gg_state, action == GAME_SAVE_STATE);
    if (action == GAME_SAVE) {
        if (!cartridge_save.loaded && !gg_sram_changed())
            return "No in-game save yet";
        return cart_save_store(&cartridge_save) ? "Cartridge save written" : "Save failed: card error";
    }
    if ((action == GAME_RESTART || action == GAME_LEAVE) &&
        gg_sram_changed() && !cart_save_store(&cartridge_save))
        return "Save failed: check SD card";
    return NULL;
}

static unsigned keys_now(void)
{
    static int candidate, accepted;
    int key = key_ladder(adc_read(ADC_KEYS));
    if (candidate == key && key != KEY_GAP)
        accepted = key;
    candidate = key;
    switch (accepted) {
    case KEY_UP: return GG_UP;
    case KEY_DOWN: return GG_DOWN;
    case KEY_LEFT: return GG_LEFT;
    case KEY_RIGHT: return GG_RIGHT;
    case KEY_B: return GG_1;
    case KEY_A: return GG_2;
    case KEY_START: return GG_START;
    default: return 0;
    }
}
#endif

static void on_tick(void)
{
    wheel_delta += wheel_steps();
}

static int run_game(const char *name)
{
    uint32_t start = ticks();
    int error = load_rom(name);
    dlog("gg: open %s: %d, %u us", name ? name : "(none)", error, ticks() - start);
    if (error) {
        dev_card("Game Gear", error == -2 ? "Unsupported ROM size" : "ROM not found or unreadable", -1, NULL);
        mdelay(1500);
        return error;
    }
#if !GG_BENCH_FRAMES
    cartridge_save = (struct cart_save){
        .prefix = "GG", .magic = 0x47534150u, .rom_crc = rom_crc,
        .ram = {{gg_sram(), GG_SRAM_BYTES}},
    };
    cart_save_load(&cartridge_save, 0xff);
#endif
    settings_load();
    for (unsigned x = 0; x < FIT_W; x++)
        xmap[x] = x * GG_SCREEN_W / FIT_W;
    memset(row_copies, 0, sizeof row_copies);
    for (unsigned y = 0; y < FIT_H; y++)
        row_copies[y * GG_SCREEN_H / FIT_H]++;
    lcd_fill(0, 0, LCD_W, LCD_H, 0);
    lcd_backlight(1);
    dac = &dac_ap30;
    audio_ring_direct(1);
    audio_start(GG_SAMPLE_RATE, 1);
    if (!audio.on) {
        audio_stop();
        dev_card("Game Gear", "Audio start failed", -1, NULL);
        mdelay(1500);
        return -3;
    }
    audio_volume((uint8_t)volume_att(settings.volume), 0);
    audio_stream_align(AUDIO_AHEAD);
    tick_hook = on_tick;

    uint32_t deadline = ticks(), start_ms = millis(), fraction = 0;
    uint32_t frame = 0, drawn = 0, late_frames = 0, worst_late = 0;
    uint32_t core_peak = 0, lcd_peak = 0, audio_peak = 0, samples = 0, audible_frames = 0;
#if !GG_BENCH_FRAMES
    struct game_menu_button menu_button = {0};
    enum game_action action = GAME_RESUME;
#endif
    dlog("gg: Fit %ux%u; %u Hz stereo", FIT_W, FIT_H, GG_SAMPLE_RATE);
#if STATE_TEST
    state_test = (struct state_probe){0};
#endif
    for (;;) {
#if STATE_TEST
        if (state_probe_step(&state_test, "GGT", rom_crc, gg_state, &frame, 510)) {
            audio_stream_align(AUDIO_AHEAD);
            deadline = ticks();
        }
#endif
#if GG_BENCH_FRAMES
        if (frame >= GG_BENCH_FRAMES)
            break;
        unsigned keys = (frame >= 130 && frame < 135) || (frame >= 340 && frame < 345) ? GG_START : 0;
        if (frame > 150) {
            if (frame % 180 < 75)
                keys |= GG_RIGHT;
            if (frame % 42 < 6)
                keys |= GG_1 | GG_2;
        }
#else
        unsigned keys;
        if (game_menu_pressed(&menu_button)) {
            static const struct game_menu pause = { "Game Gear", UI_GG, NULL, menu_action };
            action = game_menu_run(&pause, NULL);
            if (action == GAME_RESTART || action == GAME_LEAVE)
                break;
            lcd_fill(0, 0, LCD_W, LCD_H, 0);
            audio_stream_align(AUDIO_AHEAD);
            deadline = ticks();
            keys = 0;
        } else {
            keys = keys_now();
        }
#endif
        __asm volatile("cpsid i");
        int turns = wheel_delta;
        wheel_delta = 0;
        __asm volatile("cpsie i");
        if (turns) {
            int volume = settings.volume + turns;
            settings.volume = (uint8_t)(volume < 0 ? 0 : volume > 100 ? 100 : volume);
            audio_volume((uint8_t)volume_att(settings.volume), 0);
        }

        output_row = strip_source_row = draw_us = 0;
        uint32_t t = ticks();
        const int16_t *pcm;
        unsigned count = gg_frame(keys, &pcm);
#if STATE_TEST
        state_probe_pcm(&state_test, pcm, 2 * count);
#endif
        uint32_t core_us = ticks() - t - draw_us;
        if (core_us > core_peak)
            core_peak = core_us;
        if (draw_us > lcd_peak)
            lcd_peak = draw_us;
        drawn += output_row == FIT_H;

        t = ticks();
        audio_update();
        audio_rebase();
        if (audio_fill() <= 0)
            audio_stream_align(AUDIO_AHEAD);
        audio_write(pcm, count * 4);
        audio_zero_ahead(GG_FRAME_SAMPLES * 8u);
        uint32_t audio_us = ticks() - t;
        if (audio_us > audio_peak)
            audio_peak = audio_us;
#if GG_BENCH_FRAMES
        bool signal = false;
        for (unsigned i = 0; i < count * 2 && !signal; i++)
            signal = pcm[i] != 0;
        audible_frames += signal;
#endif
        samples += count;

        frame++;
        deadline += FRAME_US;
        fraction += (uint32_t)(FRAME_NUM % GG_CPU_HZ);
        if (fraction >= GG_CPU_HZ) {
            fraction -= GG_CPU_HZ;
            deadline++;
        }
        int32_t late = (int32_t)(ticks() - deadline);
        if (late > 0) {
            late_frames++;
            if ((uint32_t)late > worst_late)
                worst_late = late;
        } else {
            while ((int32_t)(ticks() - deadline) < 0)
                ;
        }
        wdt_kick();
    }
    uint32_t duration = millis() - start_ms;
    audio_update();
    dlog("gg: %u frames in %u ms, %u drawn; max late %u us, %u late frames", frame, duration, drawn, worst_late, late_frames);
    dlog("gg: peak core %u us, sound %u us, LCD %u us", core_peak, audio_peak, lcd_peak);
    dlog("gg: PCM %u frames with signal, %u samples per channel; underruns: ring %u, i2s %u",
         audible_frames, samples, audio.ring_ur, audio.i2s_ur);
    audio_stop();
    tick_hook = NULL;
    lcd_sync();
#if !GG_BENCH_FRAMES
    settings_save();
    if (action == GAME_RESTART)
        dev_chain("gg", name);
#endif
    return 0;
}

#if GG_BENCH_FRAMES
static char test_roms[8][ROM_KEY_SIZE];
static unsigned test_count;

static int collect(const struct fat_dirent *entry, void *unused)
{
    (void)unused;
    if ((entry->attr & FAT_ATTR_DIR) || !is_gg(entry->name))
        return 0;
    rom_key_format(test_roms[test_count++], 'G', entry->cluster, entry->size);
    dlog("gg: test %s", entry->name);
    return test_count == sizeof test_roms / sizeof *test_roms;
}
#endif

int main(void)
{
    clock_core_target_hz = 250000000;
    dev_quiet = 1;
    dev_start("AP30 Game Gear " BUILD_ID, 1);
    highram_on();

    if (sd_present() && !sd_init() && !fat_mount_sd()) {
#if GG_BENCH_FRAMES
        struct fat_dir dir;
        if (open_roms(&dir) && directory(&dir, "GG"))
            fat_list(&dir, collect, NULL);
        unsigned failed = 0;
        for (unsigned i = 0; i < test_count; i++)
            failed += run_game(test_roms[i]) != 0;
        dlog("emu: benchmark: GG batch complete: %u cartridges, %u load/audio errors", test_count, failed);
#else
        const char *name = BOOT_BLOCK->magic == BOOT_MAGIC ? BOOT_BLOCK->arg : NULL;
        run_game(name);
#endif
    } else {
        dev_card("Game Gear", "SD card not found", -1, NULL);
        mdelay(1500);
    }
#if !GG_BENCH_FRAMES
    while (gpio_get(PIN_WHEEL_PUSH))
        wdt_kick();
    dev_chain("main", "games");
#endif
    dev_end();
}
