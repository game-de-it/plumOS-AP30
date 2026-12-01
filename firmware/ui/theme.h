/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors */
/* The colours and measures the screens share */
#ifndef UI_THEME_H
#define UI_THEME_H

#include "lcd.h"
#include "lvgl.h"
#include "theme_data.h"

#define SCR_W      LCD_W
#define SCR_H      LCD_H
#define BAR_H      24
#define FOOT_H     24
#define BAR_PAD    (lcd_corner_inset(5) + 2)   /* text of the bars: clear of the bezel's corners */

#define C_BG       0x101114
#define C_BAR      0x1b1d22
#define C_TEXT     0xf3f2ee
#define C_DIM      0xa9abb3
#define C_SEL      0xf0902a
#define C_SEL_TEXT 0x15130f

#define UI_MENU_X 12
#define UI_TEXT_INSET 36
#define UI_WIDE_MENU (LCD_W - 2 * UI_MENU_X)
#define UI_SPLIT_MENU 178

const struct ui_colours *ui_colours(void);
const char *ui_theme_name(void);
int ui_menu_width(void);
enum ui_glyph ui_file_glyph(const char *name, const char *detail);
void ui_icon(lv_layer_t *layer, int x, int y, enum ui_glyph glyph);
void ui_heading(lv_layer_t *layer, const char *title, enum ui_glyph glyph);
void ui_row_box(lv_layer_t *layer, int x, int y, int w, int h, enum ui_glyph glyph, bool selected);
void ui_row(lv_layer_t *layer, int y, int h, enum ui_glyph glyph, bool selected, const char *main, const char *value);
void ui_details(lv_layer_t *layer, int y, int height, enum ui_glyph glyph, const char *name, const char *value);

#endif
