/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors */
#include "theme.h"
#include "pad.h"
#include <strings.h>
#include <string.h>

const struct ui_colours *ui_colours(void)
{
    return &ui_palettes[settings.theme];
}

const char *ui_theme_name(void)
{
    static const char *const names[THEME_COUNT] = {"Night signs", "Brick board", "Workshop"};
    return names[settings.theme];
}

int ui_menu_width(void)
{
    return settings.theme == THEME_WORKSHOP ? UI_SPLIT_MENU : UI_WIDE_MENU;
}

enum ui_glyph ui_file_glyph(const char *name, const char *detail)
{
    if (detail[0] == '>' && !detail[1]) {
        if (!strcasecmp(name, "GG"))
            return UI_GG;
        if (!strcasecmp(name, "NES"))
            return UI_FC;
        return UI_FOLDER;
    }

    const char *ext = strrchr(name, '.');
    if (ext) {
        if (!strcasecmp(ext, ".gg"))
            return UI_GG;
        if (!strcasecmp(ext, ".nes"))
            return UI_FC;
        if (!strcasecmp(ext, ".gb") || !strcasecmp(ext, ".gbc"))
            return UI_GB;
    }
    return UI_MUSIC;
}

void ui_icon(lv_layer_t *layer, int x, int y, enum ui_glyph glyph)
{
    const uint32_t colour = ui_icons[glyph].colour;
    pad_fill(layer, x, y, 20, 20, ui_tint(ui_colours()->bar, colour), 0);
    for (int row = 0; row < 8; row++) {
        const unsigned pixels = ui_icons[glyph].bitmap[row];
        for (int col = 0; col < 8; col++) {
            if (!(pixels & (0x80u >> col)))
                continue;
            const int start = col;
            while (col + 1 < 8 && (pixels & (0x40u >> col)))
                col++;
            pad_fill(layer, x + 2 + start * 2, y + 2 + row * 2, (col - start + 1) * 2, 2, colour, 0);
        }
    }
}

void ui_heading(lv_layer_t *layer, const char *title, enum ui_glyph glyph)
{
    ui_icon(layer, UI_MENU_X, PAD_TOP + 4, glyph);
    pad_text(layer, &ap30_font_20, C_TEXT, UI_MENU_X + 28, PAD_TOP + 2, LCD_W - 48, title, LV_TEXT_ALIGN_LEFT);
}

void ui_row_box(lv_layer_t *layer, int x, int y, int w, int h, enum ui_glyph glyph, bool selected)
{
    const struct ui_colours *c = ui_colours();
    pad_fill(layer, x, y, w, h, ui_tint(selected ? c->focus : c->row, ui_icons[glyph].colour), 0);
    if (settings.theme == THEME_BRICK) {
        pad_fill(layer, x, y, w, 2, selected ? UI_MARK : c->line, 0);
        pad_fill(layer, x, y + h - 2, w, 2, c->bar, 0);
    }
    if (selected) {
        const int cy = y + h / 2;
        pad_fill(layer, x, y, 2, h, UI_MARK, 0);
        pad_fill(layer, x + 6, cy - 3, 2, 6, UI_MARK, 0);
        pad_fill(layer, x + 8, cy - 1, 2, 2, UI_MARK, 0);
    }
    ui_icon(layer, x + 12, y + (h - 20) / 2, glyph);
}

void ui_row(lv_layer_t *layer, int y, int h, enum ui_glyph glyph, bool selected, const char *main, const char *value)
{
    const int w = ui_menu_width();
    const bool expanded = selected && settings.theme == THEME_BRICK && value[0];
    const int value_w = value[0] && !expanded && settings.theme != THEME_WORKSHOP ? 80 : 0;
    const int left = UI_MENU_X + UI_TEXT_INSET, center = y + h / 2;
    ui_row_box(layer, UI_MENU_X, y, w, h, glyph, selected);
    pad_text(layer, &ap30_font_14, C_TEXT, left, center - (expanded ? 17 : 9),
             w - UI_TEXT_INSET - 8 - value_w, main, LV_TEXT_ALIGN_LEFT);
    if (expanded)
        pad_text(layer, &ap30_font_12, C_DIM, left, center + 2, w - UI_TEXT_INSET - 8, value, LV_TEXT_ALIGN_LEFT);
    else if (value_w)
        pad_text(layer, &ap30_font_12, selected ? UI_MARK : C_DIM, UI_MENU_X + w - value_w - 8,
                 center - 8, value_w, value, LV_TEXT_ALIGN_RIGHT);
}

void ui_details(lv_layer_t *layer, int y, int height, enum ui_glyph glyph, const char *name, const char *value)
{
    const int x = UI_MENU_X + UI_SPLIT_MENU + 10, w = LCD_W - x - UI_MENU_X;
    const struct ui_colours *c = ui_colours();
    char text[64];
    pad_fill(layer, x - 5, y, 1, height, c->line, 0);
    ui_icon(layer, x, y + 12, glyph);
    pad_fit(text, sizeof text, name, &ap30_font_12, w);
    pad_text(layer, &ap30_font_12, C_TEXT, x, y + 39, w, text, LV_TEXT_ALIGN_LEFT);
    pad_fit(text, sizeof text, value, &ap30_font_12, w);
    pad_text(layer, &ap30_font_12, ui_icons[glyph].colour, x, y + 60, w, text, LV_TEXT_ALIGN_LEFT);
}
