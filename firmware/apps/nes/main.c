/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include "audio.h"
#include "board_ap30.h"
#include "cart_save.h"
#include "dac.h"
#include "devapp.h"
#include "emmc.h"
#include "fat.h"
#include "game_menu.h"
#include "rom_key.h"
#include "hifi.h"
#include "vrc7_worker.h"
#include "lcd.h"
#include "nes/nes.h"
#include "mappers/vrc6_audio.h"
#include "palettes.h"
#include "sd.h"
#include "settings.h"
#include "shim.h"
#include "snapshot.h"
#include "machine_state.h"
#include "volume.h"

#ifdef NES_LIVE_ROM
#include "live.h"
#include "usb.h"
#endif

#if NES_BENCH_FRAMES
#include "nes_probe.h"
#endif

/* 341 dots by 262 lines, NTSC dot clock 59062500/11 Hz.
 * The fixed scanline core approximates the odd-frame dot skip. */
#define FRAME_UNITS (341ull * 262 * 11)
#define DOT_CLOCK_NUM 59062500u
#define SAMPLE_RATE 44100u
#define FRAME_PERIOD (FRAME_UNITS * 1000000u)
#define SAMPLE_PERIOD (FRAME_UNITS * SAMPLE_RATE)
#define FRAME_US ((uint32_t)(FRAME_PERIOD / DOT_CLOCK_NUM))
#define PCM_MAX ((uint32_t)(SAMPLE_PERIOD / DOT_CLOCK_NUM) + 1)
#define FIT_H 222
#define STRIP_H 12
#define ROM_BYTES (288u * 1024u)
#if NES_BENCH_FRAMES && !NES_BENCH_BATCH && !STATE_TEST
#define LOCAL_ROM_BYTES (128u * 1024u)
#define VIDEO_ROWS NES_SCREEN_HEIGHT
#else
#define LOCAL_ROM_BYTES (272u * 1024u)
#define VIDEO_ROWS 1
#endif
#define AUDIO_AHEAD (4 * PCM_MAX * 4u)

extern uint8_t high_bank_mem[];
static uint8_t local_rom[LOCAL_ROM_BYTES] __attribute__((aligned(4)));
static uint8_t ppu_pixels[NES_SCREEN_PITCH * VIDEO_ROWS] __attribute__((aligned(4)));
static uint16_t strips[2][STRIP_H][LCD_W] __attribute__((aligned(4)));
static uint16_t rgb565[256];

static uint8_t fit_rows[NES_SCREEN_HEIGHT];
static unsigned display_row, strip_set;
static uint32_t display_us;
static int16_t pcm[PCM_MAX * 2] __attribute__((aligned(4)));
static uint8_t prg_ram[8192], chr_ram[8192];
static rom_t cart;
static volatile int wheel_delta;

uint32_t nes_snapshot_build_id(void)
{
    extern const uint8_t nes_state_code_start[], nes_state_code_end[];
    static uint32_t id;
    if (!id) {
        uint32_t hash = 2166136261u;
        for (const uint8_t *p = nes_state_code_start; p < nes_state_code_end; p++)
            hash = (hash ^ *p) * 16777619u;
        id = hash;
    }
    return id;
}

#if STATE_TEST
#include "state_probe.h"
static struct state_probe state_test;
#endif

#if STATE_TEST || (!NES_BENCH_FRAMES && !defined(NES_LIVE_ROM))
static struct cart_save cartridge_save;
static uint32_t rom_crc, state_sample_fraction, state_time_fraction;
#if !STATE_TEST
static bool state_restored;
static uint32_t restored_ram_crc;

static uint32_t persistent_ram_crc(void)
{
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < 2; i++)
        crc = cart_crc32_update(crc, cartridge_save.ram[i].data, cartridge_save.ram[i].size);
    return ~crc;
}
#endif

static void snapshot(struct state_stream *state)
{
    uint32_t fractions[] = {state_sample_fraction, state_time_fraction};
    state_value(state, fractions, sizeof fractions);
    if (fractions[0] >= DOT_CLOCK_NUM || fractions[1] >= DOT_CLOCK_NUM)
        state->ok = false;
    nes_snapshot(state);
    if (state->ok && state->op == STATE_LOAD) {
        state_sample_fraction = fractions[0];
        state_time_fraction = fractions[1];
    }
}

#if !STATE_TEST
static const char *menu_action(enum game_action action)
{
    if (action == GAME_SAVE_STATE || action == GAME_LOAD_STATE) {
        const char *note = state_file("FCS", rom_crc, snapshot, action == GAME_SAVE_STATE);
        if (action == GAME_LOAD_STATE && !note) {
            state_restored = true;
            restored_ram_crc = persistent_ram_crc();
        }
        return note;
    }
    if (!cartridge_save.prefix)
        return action == GAME_SAVE ? "No cartridge save memory" : NULL;
    if (action != GAME_SAVE && state_restored && restored_ram_crc == persistent_ram_crc())
        return NULL;
    if (!cart_save_store(&cartridge_save))
        return "Save failed: check SD card";
    state_restored = false;
    return action == GAME_SAVE ? "Cartridge save written" : NULL;
}
#endif
#endif

static int equal_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
        int y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
        if (x != y)
            return 0;
    }
    return *a == *b;
}

struct query {
    const char *name;
    struct fat_dirent entry;
};

static int lookup(const struct fat_dirent *entry, void *arg)
{
    struct query *query = arg;
    struct rom_key key;
    if (rom_key_parse(query->name, &key)) {
        size_t len = strlen(entry->name);
        if ((entry->attr & FAT_ATTR_DIR) || entry->cluster != key.cluster || entry->size != key.size ||
            len <= 4 || !equal_name(entry->name + len - 4, ".nes"))
            return 0;
    } else if (!equal_name(entry->name, query->name)) {
        return 0;
    }
    query->entry = *entry;
    return 1;
}

static int open_roms_dir(struct fat_dir *dir)
{
    struct query query = { .name = "ROMS" };
    if (!sd_present() || sd_init() || fat_mount_sd())
        return -1;
    fat_root(FAT_VOL_SD, dir);
    if (fat_list(dir, lookup, &query) < 0 || !query.entry.name[0] || !(query.entry.attr & FAT_ATTR_DIR))
        return -1;
    fat_dir_of(&query.entry, dir);
    return 0;
}

static int open_subdir(struct fat_dir *dir, const char *name)
{
    struct query query = { .name = name };
    if (fat_list(dir, lookup, &query) < 0 || !query.entry.name[0] || !(query.entry.attr & FAT_ATTR_DIR))
        return -1;
    fat_dir_of(&query.entry, dir);
    return 0;
}

static int find_file(const struct fat_dir *dir, const char *name, struct fat_file *file)
{
    struct query query = { .name = name };
    if (fat_list(dir, lookup, &query) < 0 || !query.entry.name[0] || (query.entry.attr & FAT_ATTR_DIR))
        return -1;
    fat_file_of(&query.entry, file);
    return 0;
}

static int open_rom(const char *name, struct fat_file *file)
{
    struct fat_dir dir;
    if (open_roms_dir(&dir))
        return -1;
    struct rom_key key;
    if (rom_key_parse(name, &key) && key.folder == 'N')
        return open_subdir(&dir, "NES") ? -1 : find_file(&dir, name, file);
    if (!strncmp(name, "NES/", 4))
        return open_subdir(&dir, "NES") ? -1 : find_file(&dir, name + 4, file);
#if NES_BENCH_BATCH
    static const char prefix[] = NES_BENCH_DIR "/";
    if (!strncmp(name, prefix, sizeof prefix - 1))
        return open_subdir(&dir, NES_BENCH_DIR) ? -1 : find_file(&dir, name + sizeof prefix - 1, file);
#endif
    return find_file(&dir, name, file);
}

#if NES_BENCH_SD && !STATE_TEST && !(NES_BENCH_BATCH && defined(NES_BENCH_ROM))
#if NES_BENCH_BATCH
#define TEST_ROM_LIMIT 32
#else
#define TEST_ROM_LIMIT 96
#endif
static char sd_test_roms[TEST_ROM_LIMIT][sizeof BOOT_BLOCK->arg];
static unsigned sd_test_count;

static int collect_nes(const struct fat_dirent *entry, void *arg)
{
    const char *prefix_path = arg;
    size_t size = strlen(entry->name), prefix = strlen(prefix_path);
    if ((entry->attr & FAT_ATTR_DIR) || size <= 4 || prefix + size >= sizeof sd_test_roms[0] ||
        !equal_name(entry->name + size - 4, ".nes"))
        return 0;
    char *dest = sd_test_roms[sd_test_count++];
    memcpy(dest, prefix_path, prefix);
    memcpy(dest + prefix, entry->name, size + 1);
    return sd_test_count == TEST_ROM_LIMIT;
}

static void find_test_roms(void)
{
    struct fat_dir dir;
    if (open_roms_dir(&dir))
        return;
#if NES_BENCH_BATCH
    if (!open_subdir(&dir, NES_BENCH_DIR))
        fat_list(&dir, collect_nes, NES_BENCH_DIR "/");
#else
    if (fat_list(&dir, collect_nes, "") < 0)
        return;
    if (sd_test_count < TEST_ROM_LIMIT && !open_subdir(&dir, "NES"))
        fat_list(&dir, collect_nes, "NES/");
#endif
}
#endif

static unsigned nes2_ram(unsigned sizes)
{
    unsigned volatile_shift = sizes & 15, nonvolatile_shift = sizes >> 4;
    return (volatile_shift ? 64u << volatile_shift : 0) +
           (nonvolatile_shift ? 64u << nonvolatile_shift : 0);
}

static int load_rom(const char *name)
{
    uint8_t header[16];
    struct fat_file file;
    struct fat_cursor cursor = {0};
#if NES_BENCH_FRAMES
    if (!name)
        memcpy(header, probe_rom, sizeof header);
    else
#endif
    if (!name || open_rom(name, &file) || fat_pread(&file, &cursor, 0, header, sizeof header) != sizeof header)
        return -1;

    if (memcmp(header, "NES\x1a", 4) || !header[4] || (header[7] & 3))
        return -2;
    unsigned mapper_number = (header[6] >> 4) | (header[7] & 0xf0);
    unsigned format = header[7] & 0x0c;
    unsigned prg_ram_bytes = sizeof prg_ram;
    bool mixed_chr = mapper_number == 77 || mapper_number == 119;
    unsigned chr_ram_bytes = !header[5] || mixed_chr ? sizeof chr_ram : 0;
    if (mapper_number == 13)
        chr_ram_bytes = 16384;
    else if (mapper_number == 30)
        chr_ram_bytes = 32768;
    if (format == 8) {
        unsigned region = header[12] & 3;
        if (region == 1 || region == 3 || (header[8] && !(mapper_number == 85 && header[8] == 0x20)) || header[9])
            return -2;
        unsigned declared_prg_ram = nes2_ram(header[10]);
        unsigned declared_chr_ram = nes2_ram(header[11]);
        if (declared_prg_ram > 32768 || declared_chr_ram > 32768)
            return -2;
        if (declared_prg_ram > prg_ram_bytes)
            prg_ram_bytes = (declared_prg_ram + 8191) & ~8191u;
        if (declared_chr_ram > chr_ram_bytes)
            chr_ram_bytes = (declared_chr_ram + 8191) & ~8191u;
    } else if (format || (header[9] & 1)) {
        return -2;
    }
    if (format != 8 && mapper_number == 5)
        prg_ram_bytes = 32768;
    if (header[5] && chr_ram_bytes && !mixed_chr)
            return -2;
    uint32_t prg = (uint32_t)header[4] * 16384;
    uint32_t chr = (uint32_t)header[5] * 8192;
    uint32_t body = sizeof header + (header[6] & 4 ? 512u : 0);
    uint32_t reserved = mapper_number == 85 ? VRC7_RESERVED_BYTES : 0;
    uint32_t high_available = ROM_BYTES - reserved;
    uint32_t head = prg < high_available ? prg : high_available;
    uint32_t tail = prg - head;
    bool local_chr = chr > high_available - head;
    unsigned local_used = tail + (local_chr ? chr : 0);
    unsigned extra_prg_ram = prg_ram_bytes > sizeof prg_ram ? prg_ram_bytes : 0;
    unsigned extra_chr_ram = chr_ram_bytes > sizeof chr_ram ? chr_ram_bytes : 0;
    if (local_used + extra_prg_ram + extra_chr_ram > LOCAL_ROM_BYTES)
        return -3;

    cart.type = ROM_TYPE_INES;
    cart.system = SYS_NES_NTSC;
    cart.mapper_number = (uint8)mapper_number;
    if (!mmc_supported(cart.mapper_number)) {
        dlog("nes: mapper %u is unavailable", cart.mapper_number);
        return -4;
    }
    cart.fourscreen = (header[6] & 8) != 0;
    cart.mirroring = cart.fourscreen ? PPU_MIRROR_FOUR : header[6] & 1 ? PPU_MIRROR_VERT : PPU_MIRROR_HORI;
    cart.prg_rom_banks = (int)(prg / ROM_PRG_BANK_SIZE);
    cart.chr_rom_banks = (int)(chr / ROM_CHR_BANK_SIZE);
    cart.prg_ram_banks = (int)(prg_ram_bytes / ROM_PRG_BANK_SIZE);
    cart.chr_ram_banks = (int)(chr_ram_bytes / ROM_CHR_BANK_SIZE);
    cart.prg_rom = high_bank_mem + reserved;
    cart.prg_rom_tail = tail ? local_rom : NULL;
    cart.prg_rom_head_bytes = head;
    cart.chr_rom = chr ? (local_chr ? local_rom + tail : cart.prg_rom + head) : NULL;
    cart.prg_ram = extra_prg_ram ? local_rom + local_used : prg_ram;
    cart.chr_ram = extra_chr_ram ? local_rom + local_used + extra_prg_ram : chr_ram;
    memset(cart.prg_ram, 0, prg_ram_bytes);
    memset(cart.chr_ram, 0, chr_ram_bytes);
    if (mapper_number == 85) {
        hifi_prepare();
        hifi_set_div(2); /* 500 MHz PLL / 2 */
    }
    uint8_t trainer[512];
#if NES_BENCH_FRAMES
    if (!name) {
        memcpy(cart.prg_rom, probe_rom + body, prg);
        memcpy(cart.chr_rom, probe_rom + body + prg, chr);
    } else
#endif
    {
        if (fat_pread(&file, &cursor, body, cart.prg_rom, head) != (int)head ||
            (tail && fat_pread(&file, &cursor, body + head, cart.prg_rom_tail, tail) != (int)tail) ||
            (chr && fat_pread(&file, &cursor, body + prg, cart.chr_rom, chr) != (int)chr) ||
            ((header[6] & 4) && fat_pread(&file, &cursor, sizeof header, trainer, sizeof trainer) != sizeof trainer))
            return -1;
    }
    if (mapper_number == 85 && vrc7_worker_start())
        return -5;
    if (!nes_init(SYS_NES_NTSC, SAMPLE_RATE, true, NULL) || nes_insertcart(&cart))
        return -4;
#if STATE_TEST || (!NES_BENCH_FRAMES && !defined(NES_LIVE_ROM))
    /* iNES batteries back PRG RAM. NES 2.0 specifies nonvolatile PRG and CHR separately. */
    unsigned saved_prg = 0, saved_chr = 0;
    if (header[6] & 2) {
        saved_prg = format == 8 ? nes2_ram(header[10] & 0xf0) : prg_ram_bytes;
        saved_chr = format == 8 ? nes2_ram(header[11] & 0xf0) : 0;
    }
    uint32_t crc = cart_crc32_update(UINT32_MAX, header, sizeof header);
    if (header[6] & 4)
        crc = cart_crc32_update(crc, trainer, sizeof trainer);
    crc = cart_crc32_update(crc, cart.prg_rom, head);
    crc = cart_crc32_update(crc, cart.prg_rom_tail, tail);
    crc = cart_crc32_update(crc, cart.chr_rom, chr);
    rom_crc = ~crc;
    if (!STATE_TEST && (saved_prg || saved_chr)) {
        cartridge_save = (struct cart_save){
            .prefix = "FC", .magic = 0x46534150u, .rom_crc = rom_crc,
            .ram = {{cart.prg_ram, saved_prg}, {cart.chr_ram, saved_chr}},
        };
        cart_save_load(&cartridge_save, 0);
    }
    if (!cartridge_save.loaded && (header[6] & 4))
#else
    if (header[6] & 4)
#endif
        memcpy(cart.prg_ram + 0x1000, trainer, sizeof trainer);
    nes_setvidbuf(ppu_pixels);
    nes_getptr()->scanline_buffer = VIDEO_ROWS == 1;
    input_connect(0, NES_JOYPAD);
    dlog("nes: mapper %u, PRG %u, CHR %u bytes preloaded", cart.mapper_number, prg, chr);
    return 0;
}

static void init_picture(void)
{
    for (unsigned i = 0; i < 64; i++) {
        const uint8_t *rgb = nes_palettes[0] + 3 * i;
        uint16_t color = (rgb[0] & 0xf8u) << 8 | (rgb[1] & 0xfcu) << 3 | rgb[2] >> 3;
        for (unsigned flag = 0; flag < 4; flag++)
            rgb565[i + flag * 64] = color;
    }
    for (unsigned y = 0; y < FIT_H; y++)
        fit_rows[8 + y * 224 / FIT_H] = 1;
    lcd_fill(0, 0, LCD_W, LCD_H, 0);
}

/* 296:256 reduces to 37:32. Each source color is looked up once. */
static inline void expand_fit(uint16_t *dst, const uint8_t *src)
{
    for (unsigned group = 0; group < 8; group++, src += 32, dst += 37) {
        uint16_t p0 = rgb565[src[0]];
        uint16_t p1 = rgb565[src[1]];
        uint16_t p2 = rgb565[src[2]];
        uint16_t p3 = rgb565[src[3]];
        uint16_t p4 = rgb565[src[4]];
        uint16_t p5 = rgb565[src[5]];
        uint16_t p6 = rgb565[src[6]];
        uint16_t p7 = rgb565[src[7]];
        uint16_t p8 = rgb565[src[8]];
        uint16_t p9 = rgb565[src[9]];
        uint16_t p10 = rgb565[src[10]];
        uint16_t p11 = rgb565[src[11]];
        uint16_t p12 = rgb565[src[12]];
        uint16_t p13 = rgb565[src[13]];
        uint16_t p14 = rgb565[src[14]];
        uint16_t p15 = rgb565[src[15]];
        uint16_t p16 = rgb565[src[16]];
        uint16_t p17 = rgb565[src[17]];
        uint16_t p18 = rgb565[src[18]];
        uint16_t p19 = rgb565[src[19]];
        uint16_t p20 = rgb565[src[20]];
        uint16_t p21 = rgb565[src[21]];
        uint16_t p22 = rgb565[src[22]];
        uint16_t p23 = rgb565[src[23]];
        uint16_t p24 = rgb565[src[24]];
        uint16_t p25 = rgb565[src[25]];
        uint16_t p26 = rgb565[src[26]];
        uint16_t p27 = rgb565[src[27]];
        uint16_t p28 = rgb565[src[28]];
        uint16_t p29 = rgb565[src[29]];
        uint16_t p30 = rgb565[src[30]];
        uint16_t p31 = rgb565[src[31]];

        dst[0] = p0;
        dst[1] = p0;
        dst[2] = p1;
        dst[3] = p2;
        dst[4] = p3;
        dst[5] = p4;
        dst[6] = p5;
        dst[7] = p6;
        dst[8] = p6;
        dst[9] = p7;
        dst[10] = p8;
        dst[11] = p9;
        dst[12] = p10;
        dst[13] = p11;
        dst[14] = p12;
        dst[15] = p12;
        dst[16] = p13;
        dst[17] = p14;
        dst[18] = p15;
        dst[19] = p16;
        dst[20] = p17;
        dst[21] = p18;
        dst[22] = p19;
        dst[23] = p19;
        dst[24] = p20;
        dst[25] = p21;
        dst[26] = p22;
        dst[27] = p23;
        dst[28] = p24;
        dst[29] = p25;
        dst[30] = p25;
        dst[31] = p26;
        dst[32] = p27;
        dst[33] = p28;
        dst[34] = p29;
        dst[35] = p30;
        dst[36] = p31;
    }
}

static void draw_line(const uint8_t *src, unsigned y)
{
#if STATE_TEST
    if (state_test.phase == 1 || state_test.phase == 2)
        state_probe_hash(&state_test.video, src, NES_SCREEN_WIDTH);
#endif
    if (!fit_rows[y])
        return;
    uint32_t start = ticks();
    unsigned in_strip = display_row % STRIP_H;
    uint16_t *dst = strips[strip_set][in_strip];
    expand_fit(dst, src);
    display_row++;
    if (in_strip == STRIP_H - 1 || display_row == FIT_H) {
        unsigned rows = in_strip + 1;
        lcd_blit(0, (LCD_H - FIT_H) / 2 + display_row - rows, LCD_W, rows, strips[strip_set][0]);
        strip_set ^= 1;
    }
    display_us += ticks() - start;
}

#if !NES_BENCH_FRAMES
static unsigned keys_now(void)
{
    static int candidate, accepted;
    int k = key_ladder(adc_read(ADC_KEYS));
    if (candidate == k && k != KEY_GAP)
        accepted = k;
    candidate = k;
    switch (accepted) {
    case KEY_RIGHT: return NES_PAD_RIGHT;
    case KEY_LEFT:  return NES_PAD_LEFT;
    case KEY_UP:    return NES_PAD_UP;
    case KEY_DOWN:  return NES_PAD_DOWN;
    case KEY_A:     return NES_PAD_A;
    case KEY_B:     return NES_PAD_B;
    case KEY_START: return NES_PAD_START;
    case KEY_SELECT:return NES_PAD_SELECT;
    default:        return 0;
    }
}

#endif

static void on_tick(void)
{
    wheel_delta += wheel_steps();
}

static unsigned period_tick(uint32_t *remainder, uint32_t whole, uint32_t fraction)
{
    *remainder += fraction;
    if (*remainder >= DOT_CLOCK_NUM) {
        *remainder -= DOT_CLOCK_NUM;
        whole++;
    }
    return whole;
}

#if NES_BENCH_FRAMES && !NES_BENCH_BATCH && !STATE_TEST
static void picture_sample(unsigned frame)
{
    static const char hex[] = "0123456789abcdef";
    char row[129];
    for (unsigned y = 0; y < 56; y++) {
        const uint8_t *src = NES_SCREEN_GETPTR(ppu_pixels, 0, 8 + y * 4);
        for (unsigned x = 0; x < 64; x++) {
            unsigned color = src[x * 4] & 63;
            row[2 * x] = hex[color >> 4];
            row[2 * x + 1] = hex[color & 15];
        }
        row[128] = 0;
        dlog("nes: shot %u row %u %s", frame, y, row);
    }
}
#endif

static int run_game(const char *name, bool autodetect)
{
#if NES_BENCH_BATCH
    unsigned log_checkpoint;
    dlog_text(&log_checkpoint);
#endif
    highram_on();
    uint32_t load_start = ticks();
    int status = load_rom(name);
    if (autodetect) {
        dlog("nes: SD cartridge %s: %d", name, status);
        if (status)
            return status;
    }
    dlog("nes: open %s: %d, %u us", name ? name : "built-in probe", status, ticks() - load_start);
    if (status) {
        vrc7_worker_stop();
        const char *reason = status == -3 ? "ROM exceeds NES memory" :
                             status == -5 ? "VRC7 audio core failed" :
                             status == -4 ? "Unsupported mapper" :
                             status == -2 ? "Unsupported NES ROM format" : "ROM not found or unreadable";
        dev_card("NES", reason, -1, name);
        mdelay(2500);
#if !NES_BENCH_FRAMES && !defined(NES_LIVE_ROM)
        if (name)
            dev_chain("main", "games");
#else
        dlog("emu: benchmark: NES could not start");
#endif
        return status;
    }

#if !NES_BENCH_FRAMES && !defined(NES_LIVE_ROM)
    int settings_status = settings_load();
#else
    settings_load();
#endif
#ifdef NES_LIVE_ROM
    nes_live_start();
#endif
    init_picture();
    nes_getptr()->line_func = draw_line;
    dac = &dac_ap30;
    audio_ring_direct(1);
    int sound_status = audio_start(SAMPLE_RATE, 1);
    if (!audio.on) {
        vrc7_worker_stop();
        dev_card("NES", "Audio start failed", -1, name);
        mdelay(2500);
#if !NES_BENCH_FRAMES && !defined(NES_LIVE_ROM)
        if (name)
            dev_chain("main", "games");
#else
        dlog("emu: benchmark: NES could not start");
#endif
        return -6;
    }
    audio_volume((uint8_t)volume_att(settings.volume), 0);
    audio_stream_align(AUDIO_AHEAD);
    lcd_backlight(1);
    tick_hook = on_tick;

    uint32_t frame = 0, sample_fraction = 0, time_fraction = 0, start_ms = millis(), deadline = ticks();
    uint32_t worst_late = 0, cpu_peak = 0, audio_peak = 0, lcd_peak = 0;
    uint32_t audio_signal = 0, pcm_sent = 0, picture_hash = 2166136261u;
    unsigned drawn = 0, late_frames = 0;
#if !NES_BENCH_FRAMES && !defined(NES_LIVE_ROM)
    struct game_menu_button menu_button = {0};
    enum game_action action = GAME_RESUME;
#elif !NES_BENCH_FRAMES
    unsigned exit_since = millis();
#endif
    dlog("nes: sound start %d, fit %ux%u", sound_status, LCD_W, FIT_H);
#if NES_BENCH_FRAMES
    unsigned frame_limit = NES_BENCH_FRAMES;
#if NES_BENCH_BATCH
    if (cart.mapper_number == 232 && frame_limit < 1200)
        frame_limit = 1200;
#endif
#endif
#if STATE_TEST
    state_test = (struct state_probe){0};
    uint32_t checkpoint = 660, active_vrc7 = 0;
    unsigned continuous_vrc7 = 0;
#endif
    for (;;) {
#if STATE_TEST
        state_sample_fraction = sample_fraction;
        state_time_fraction = time_fraction;
        if (state_probe_step(&state_test, "FCT", rom_crc, snapshot, &frame, checkpoint)) {
            sample_fraction = state_sample_fraction;
            time_fraction = state_time_fraction;
            audio_stream_align(AUDIO_AHEAD);
            deadline = ticks();
        }
#endif
#ifdef NES_LIVE_ROM
        if (nes_live_stop_requested())
            break;
#endif
#if NES_BENCH_FRAMES
        if (frame >= frame_limit)
            break;
        unsigned input = frame % 120 >= 60 ? NES_PAD_A : 0;
#if STATE_TEST
        if (cart.mapper_number == 85 && frame % 160 >= 70 && frame % 160 < 76)
            input = NES_PAD_START;
#endif
#if NES_BENCH_SD
        if (cart.mapper_number == 24) {
            unsigned stage = frame % 150;
            if (frame < 1500) {
                input = stage >= 70 && stage < 78 ? NES_PAD_START :
                        stage >= 100 && stage < 108 ? NES_PAD_A : 0;
            } else {
                input = stage < 135 ? NES_PAD_RIGHT : 0;
                if (stage >= 40 && stage < 48)
                    input |= NES_PAD_A;
                if (stage >= 78 && stage < 86)
                    input |= NES_PAD_B;
            }
        } else if (name) {
            if ((frame >= 120 && frame < 130)
#if NES_BENCH_BATCH
                || (frame >= 380 && frame < 390)
#endif
               )
                input |= NES_PAD_START;
            if (frame > 140 && frame % 240 < 150)
                input |= NES_PAD_RIGHT;
        }
#if NES_BENCH_BATCH
        if (cart.mapper_number == 232) {
            /* Wait for the multicart menu and start the selected game. */
            input = 0;
            if ((frame >= 150 && frame < 155) || (frame >= 380 && frame < 385) ||
                (frame >= 740 && frame < 745))
                input |= NES_PAD_START;
            if (frame > 160 && frame % 150 < 85)
                input |= NES_PAD_RIGHT;
            if (frame > 180 && frame % 40 < 6)
                input |= NES_PAD_A;
        }
#endif
#endif
#elif defined(NES_LIVE_ROM)
        unsigned input = keys_now();
        if (!gpio_get(PIN_WHEEL_PUSH))
            exit_since = millis();
        else if (millis() - exit_since >= 500)
            break;
#else
        unsigned input;
        if (game_menu_pressed(&menu_button)) {
            static const struct game_menu pause = { "Famicom / NES", UI_FC, NULL, menu_action };
            state_sample_fraction = sample_fraction;
            state_time_fraction = time_fraction;
            action = game_menu_run(&pause, NULL);
            if (action == GAME_RESTART || action == GAME_LEAVE)
                break;
            if (action == GAME_LOAD_STATE) {
                sample_fraction = state_sample_fraction;
                time_fraction = state_time_fraction;
            }
            lcd_fill(0, 0, LCD_W, LCD_H, 0);
            audio_stream_align(AUDIO_AHEAD);
            deadline = ticks();
            input = 0;
        } else {
            input = keys_now();
        }
#endif
        __asm volatile ("cpsid i");
        int turns = wheel_delta;
        wheel_delta = 0;
        __asm volatile ("cpsie i");
        if (turns) {
            int level = settings.volume + turns;
            settings.volume = (uint8_t)(level < 0 ? 0 : level > 100 ? 100 : level);
            audio_volume((uint8_t)volume_att(settings.volume), 0);
        }
        input_update(0, (int)input);
        display_row = display_us = 0;
        uint32_t now = ticks();
        nes_emulate(true);
        uint32_t work_elapsed = ticks() - now;
        uint32_t core_elapsed = work_elapsed - display_us;

        now = ticks();
        unsigned count = period_tick(&sample_fraction, SAMPLE_PERIOD / DOT_CLOCK_NUM, SAMPLE_PERIOD % DOT_CLOCK_NUM);
        if (cart.mapper_number == 85)
            vrc7_worker_publish(nes6502_getcycles() + 32);
        apu_process(pcm, count, true);
#if STATE_TEST
        state_probe_pcm(&state_test, pcm, 2 * count);
        if (cart.mapper_number == 85 && !state_test.phase) {
            uint32_t writes, lost, audible;
            vrc7_statistics(&writes, &lost, &audible);
            continuous_vrc7 = audible - active_vrc7 > 150 ? continuous_vrc7 + 1 : 0;
            active_vrc7 = audible;
            if (continuous_vrc7 == 30 && frame + 1 < checkpoint) {
                checkpoint = frame + 1;
                dlog("state probe VRC7: snapshot at frame %u after 30 frames with FM signal", checkpoint);
            }
        }
#endif
        if (cart.mapper_number == 85 && vrc7_worker_failed())
            break;
        audio_update();
        audio_rebase();
        if (audio_fill() <= 0)
            audio_stream_align(AUDIO_AHEAD);
        audio_write(pcm, count * 4);
        audio_zero_ahead(2 * PCM_MAX * 4);
        uint32_t sound_elapsed = ticks() - now;

        uint32_t lcd_elapsed = display_us;
        drawn++;
#if NES_BENCH_FRAMES
        if (pcm[0] || pcm[31] || pcm[127] || pcm[511])
            audio_signal++;
        pcm_sent += count;
#if !NES_BENCH_BATCH && !STATE_TEST
        if (cart.mapper_number == 24 && (frame == 1200 || frame == 2800))
            picture_sample(frame);
#endif
        if (frame % 120 == 0)
            for (unsigned i = 0; i < sizeof ppu_pixels; i += 41)
                picture_hash = (picture_hash ^ ppu_pixels[i]) * 16777619u;
#endif
        if (core_elapsed > cpu_peak) cpu_peak = core_elapsed;
        if (sound_elapsed > audio_peak) audio_peak = sound_elapsed;
        if (lcd_elapsed > lcd_peak) lcd_peak = lcd_elapsed;
        frame++;
        deadline += period_tick(&time_fraction, FRAME_US, FRAME_PERIOD % DOT_CLOCK_NUM);
        int32_t late = (int32_t)(ticks() - deadline);
        if (late > 0) {
            late_frames++;
            if ((uint32_t)late > worst_late) worst_late = (uint32_t)late;
            if (late > 5 * (int32_t)FRAME_US) deadline = ticks();
        }
#ifdef NES_LIVE_ROM
        nes_live_stats.frames = frame;
        nes_live_stats.milliseconds = millis() - start_ms;
        nes_live_stats.max_late_us = worst_late;
        nes_live_stats.late_frames = late_frames;
        nes_live_stats.ring_underruns = audio.ring_ur;
        nes_live_stats.i2s_underruns = audio.i2s_ur;
        nes_live_stats.cpu_us = cpu_peak;
        nes_live_stats.audio_us = audio_peak;
        nes_live_stats.lcd_us = lcd_peak;
        vrc7_statistics(&nes_live_stats.fm_writes, &nes_live_stats.fm_dropped, &nes_live_stats.fm_samples);
        do {
            usb_service();
        } while (!nes_live_stop_requested() && (int32_t)(ticks() - deadline) < 0);
#else
        if (late <= 0)
            while ((int32_t)(ticks() - deadline) < 0)
                ;
#endif
        wdt_kick();
    }
    uint32_t duration = millis() - start_ms;
    audio_update();
    uint32_t ring_underruns = audio.ring_ur, i2s_underruns = audio.i2s_ur;
#if NES_BENCH_BATCH
    audio_stop();
    dlog_truncate(log_checkpoint);
    dlog("nes: mapper %u, %s", cart.mapper_number, name);
#endif
    dlog("nes: %u frames in %u ms, %u drawn; max late %u us, %u late frames", frame, duration, drawn, worst_late, late_frames);
    dlog("nes: peak core %u us, sound %u us, LCD %u us", cpu_peak, audio_peak, lcd_peak);
    dlog("nes: PCM %u frames with signal, %u samples per channel, picture %08x; underruns: ring %u, i2s %u",
         audio_signal, pcm_sent, picture_hash, ring_underruns, i2s_underruns);
#if !NES_BENCH_BATCH
    audio_stop();
#endif
    tick_hook = NULL;
#ifdef NES_LIVE_ROM
    dlog("nes: VRC7 FM %u writes, %u lost, %u audible samples",
         nes_live_stats.fm_writes, nes_live_stats.fm_dropped, nes_live_stats.fm_samples);
    dlog("nes: live measurement ended");
    usb_stop();
#endif
    vrc7_worker_stop();
#if NES_BENCH_FRAMES
    if (cart.mapper_number == 69) {
        extern void sunsoft5b_statistics(uint32 *writes, uint32 *dropped, uint32 *active);
        uint32 writes, dropped, active;
        sunsoft5b_statistics(&writes, &dropped, &active);
        dlog("nes: Sunsoft 5B: %u writes, %u dropped, %u audible samples", writes, dropped, active);
    }
    if (cart.mapper_number == 24) {
        vrc6_audio_stats_t stats = vrc6_audio_stats();
        dlog("nes: VRC6 samples with signal pulse 1 %u, pulse 2 %u, saw %u; writes %u, dropped %u",
             stats.audible[0], stats.audible[1], stats.audible[2], stats.writes, stats.dropped);
    }
#if !NES_BENCH_BATCH
    dlog("emu: benchmark starts from cartridge boot, picture fit");
    dlog("emu: benchmark: %u of %u frames exceeded %u us", late_frames, frame, FRAME_US);
#endif
#elif !defined(NES_LIVE_ROM)
    if (!settings_status)
        settings_save();
    if (name && action == GAME_RESTART)
        dev_chain("nes", name);
    if (name)
        dev_chain("main", "games");
#endif
    return 0;
}

int main(void)
{
    clock_core_target_hz = 250000000;
    dev_quiet = 1;
    dev_start("AP30 NES " BUILD_ID, 1);
#if STATE_TEST
    static const char *const names[] = {
#if STATE_VRC7_PROBE
        NULL,
#elif defined(NES_BENCH_ROM)
        NES_BENCH_ROM,
#else
        "NES/Baltron.nes", "NES/Akumajou Densetsu.nes", "NES/Lagrange Point (Japan).nes",
#endif
    };
    unsigned failed = 0;
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++)
        failed += run_game(names[i], false) != 0;
    dlog("emu: benchmark: NES state tests complete (%u load errors)", failed);
#elif NES_BENCH_BATCH
#ifdef NES_BENCH_ROM
    unsigned failed = run_game(NES_BENCH_ROM, false) != 0;
    dlog("emu: benchmark: NES batch complete: 1 cartridges, %u load/audio errors", failed);
#else
    find_test_roms();
    unsigned failed = 0;
    for (unsigned i = 0; i < sd_test_count; i++)
        failed += run_game(sd_test_roms[i], false) != 0;
    dlog("emu: benchmark: NES batch complete: %u cartridges, %u load/audio errors", sd_test_count, failed);
#endif
#else
    const char *name = BOOT_BLOCK->magic == BOOT_MAGIC && BOOT_BLOCK->arg[0] ? BOOT_BLOCK->arg : NULL;
#ifdef NES_LIVE_ROM
    name = NES_LIVE_ROM;
#endif
#ifdef NES_BENCH_ROM
    if (!name)
        name = NES_BENCH_ROM;
#endif
#if NES_BENCH_SD
    if (!name) {
        highram_on();
        find_test_roms();
        for (unsigned i = 0; i < sd_test_count; i++) {
            if (!run_game(sd_test_roms[i], true))
                dev_end();
        }
    }
#endif
    run_game(name, false);
#endif
    dev_end();
}
