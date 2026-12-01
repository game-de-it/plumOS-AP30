/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <string.h>
#include "lvgl.h"
#include "fwblob.h"
#include "shim.h"

#define JP_FONT_MAGIC 0x3146504au
#define JP_FONT_HEADER 0x158u
#define SLOT_COUNT 8u
#define RECORD_BYTES 32u

static struct {
    uint32_t sector[SLOT_COUNT];
    uint32_t data[SLOT_COUNT][128];
    uint8_t alpha[16 * 16];
} cache __attribute__((section(".screenram")));

static uint32_t glyph_lba;
static bool initialized;

static const uint8_t *glyph_record(uint32_t letter)
{
    if (letter < 128 || letter > 0xffff)
        return NULL;
    if (!initialized) {
        initialized = true;
        for (unsigned i = 0; i < SLOT_COUNT; i++)
            cache.sector[i] = UINT32_MAX;
        uint32_t length, slot = BOOT_BLOCK->magic == BOOT_MAGIC ? BOOT_BLOCK->slot : 0;
        if (slot <= 1 &&
            !fw_blob((int)slot, JP_FONT_HEADER, JP_FONT_MAGIC, cache.data[0], &glyph_lba, &length) &&
            length == 512u + RECORD_BYTES * 65536u)
            glyph_lba++;
        else
            glyph_lba = 0;
    }
    if (!glyph_lba)
        return NULL;
    unsigned offset = letter * RECORD_BYTES;
    unsigned sector = offset / 512;
    unsigned index = sector % SLOT_COUNT;
    if (cache.sector[index] != sector) {
        cache.sector[index] = UINT32_MAX;
        if (svc_int_read(glyph_lba + sector, 1, cache.data[index]))
            return NULL;
        cache.sector[index] = sector;
    }
    const uint8_t *record = (const uint8_t *)cache.data[index] + offset % 512;
    return record[0] && record[1] <= 16 && record[2] <= 16 && record[1] * record[2] <= 208 ? record : NULL;
}

static bool glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t letter, uint32_t next)
{
    (void)font;
    (void)next;
    const uint8_t *record = glyph_record(letter);
    if (!record)
        return false;
    *out = (lv_font_glyph_dsc_t){
        .adv_w = record[0], .box_w = record[1], .box_h = record[2],
        .ofs_x = (int8_t)record[4], .ofs_y = (int8_t)record[5], .stride = 16,
        .format = LV_FONT_GLYPH_FORMAT_A8, .gid.index = letter,
    };
    return true;
}

static const void *glyph_bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *buf)
{
    const uint8_t *record = glyph_record(glyph->gid.index);
    if (!record)
        return NULL;
    uint8_t *alpha = cache.alpha;
    unsigned stride = 16;
    if (!glyph->req_raw_bitmap) {
        buf = lv_draw_buf_reshape(buf, LV_COLOR_FORMAT_A8, glyph->box_w, glyph->box_h, LV_STRIDE_AUTO);
        if (!buf)
            return NULL;
        alpha = buf->data;
        stride = buf->header.stride;
    }
    memset(alpha, 0, stride * glyph->box_h);
    unsigned bit = 0;
    for (unsigned y = 0; y < glyph->box_h; y++)
        for (unsigned x = 0; x < glyph->box_w; x++, bit++)
            alpha[y * stride + x] = record[6 + bit / 8] & (0x80 >> (bit & 7)) ? 255 : 0;
    return glyph->req_raw_bitmap ? (const void *)alpha : (const void *)buf;
}

const lv_font_t ap30_font_ja = {
    .get_glyph_dsc = glyph_dsc,
    .get_glyph_bitmap = glyph_bitmap,
    .line_height = 16,
    .base_line = 3,
    .static_bitmap = 1,
};
