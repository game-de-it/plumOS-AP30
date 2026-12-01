/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors */
#ifndef UI_THEME_DATA_H
#define UI_THEME_DATA_H

#include <stdint.h>
#include "settings.h"

#define UI_MARK 0xffce81u

struct ui_colours { uint32_t bg, bar, row, focus, line; };
enum ui_glyph {
    UI_FOLDER, UI_GB, UI_GG, UI_FC, UI_MUSIC, UI_DISC, UI_HEART, UI_SHUFFLE,
    UI_SCREEN, UI_TIMER, UI_USB, UI_SETTINGS, UI_INFO, UI_REBUILD,
    UI_RESUME, UI_SAVE, UI_EXIT
};

struct ui_icon_style { uint32_t colour; uint8_t bitmap[8]; };
extern const struct ui_colours ui_palettes[THEME_COUNT];
extern const struct ui_icon_style ui_icons[];

static inline uint32_t ui_tint(uint32_t base, uint32_t colour)
{
    return ((base & 0xfcfcfcu) >> 2) * 3 + ((colour & 0xfcfcfcu) >> 2);
}

#endif
