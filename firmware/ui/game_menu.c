/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include <stddef.h>
#include "game_menu.h"
#include "audio.h"
#include "board_ap30.h"
#include "lcd.h"
#include "text.h"

#define MENU_X 25
#define MENU_RIGHT (LCD_W - MENU_X)
#define ROW_Y 53
#define ROW_STEP 21
#define ROW_H 19
#define INK 0xf3f2eeu
#define DIM 0xa9abb3u

static const struct {
    const char *label;
    const char *detail;
    enum ui_glyph icon;
} rows[] = {
    [GAME_RESUME]  = {"Back to the game", "Resume", UI_RESUME},
    [GAME_PICTURE] = {"Picture", "Picture", UI_SCREEN},
    [GAME_SAVE]    = {"Save now", "Save", UI_SAVE},
    [GAME_SAVE_STATE] = {"Save State", "Snapshot", UI_SAVE},
    [GAME_LOAD_STATE] = {"Load State", "Restore", UI_FOLDER},
    [GAME_RESTART] = {"Start again", "Restart", UI_REBUILD},
    [GAME_LEAVE]   = {"Leave the game", "Exit", UI_EXIT},
};
#define ROW_COUNT (sizeof rows / sizeof rows[0])

static uint16_t colour(uint32_t rgb)
{
    return RGB((uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb);
}

static void block(int x, int y, int w, int h, uint32_t rgb)
{
    lcd_fill(x, y, w, h, colour(rgb));
}

static void label(int x, int y, const char *text, int right, uint32_t ink, uint32_t bg)
{
    text_draw(x, y, text, right, colour(ink), colour(bg));
}

static void icon(int x, int y, enum ui_glyph glyph, uint32_t bg)
{
    const struct ui_icon_style *style = &ui_icons[glyph];
    block(x, y, 18, 18, ui_tint(bg, style->colour));
    for (int row = 0; row < 8; row++) {
        unsigned pixels = style->bitmap[row];
        for (int col = 0; col < 8; col++) {
            if (!(pixels & (0x80u >> col)))
                continue;
            int first = col;
            while (col < 7 && (pixels & (0x40u >> col)))
                col++;
            block(x + 1 + first * 2, y + 1 + row * 2, (col - first + 1) * 2, 2, style->colour);
        }
    }
}

static void draw(const struct game_menu *menu, unsigned select, const char *note)
{
    const struct ui_colours *c = &ui_palettes[settings.theme];
    const bool brick = settings.theme == THEME_BRICK;
    const bool split = settings.theme == THEME_WORKSHOP;
    const int end = split ? 175 : MENU_RIGHT;
    const char *picture = menu->picture ? menu->picture(false) : "Fit";

    block(0, 0, LCD_W, LCD_H, c->bg);
    block(MENU_X, 27, MENU_RIGHT - MENU_X, 24, c->bar);
    block(MENU_X, 50, MENU_RIGHT - MENU_X, 1, c->line);
    icon(MENU_X + 11, 29, menu->console, c->bar);
    label(MENU_X + 38, 30, menu->title, MENU_RIGHT - 12, INK, c->bar);
    for (unsigned row = 0; row < ROW_COUNT; row++) {
        int y = ROW_Y + ROW_STEP * (int)row;
        uint32_t bg = ui_tint(row == select ? c->focus : c->row, ui_icons[rows[row].icon].colour);
        block(MENU_X, y, end - MENU_X, ROW_H, bg);
        if (brick) {
            block(MENU_X, y, end - MENU_X, 2, row == select ? UI_MARK : c->line);
            block(MENU_X, y + ROW_H - 2, end - MENU_X, 2, c->bar);
        }
        if (row == select)
            block(MENU_X, y, 2, ROW_H, UI_MARK);
        icon(MENU_X + 10, y, rows[row].icon, c->bar);
        label(MENU_X + 35, y + 1, rows[row].label, end - (row == GAME_PICTURE && !split ? 63 : 6), INK, bg);
        if (!split && row == GAME_PICTURE)
            label(end - 56, y + 1, picture, end - 5, UI_MARK, bg);
    }
    if (split) {
        block(end + 7, ROW_Y, 1, ROW_STEP * (int)ROW_COUNT - 3, c->line);
        icon(end + 15, ROW_Y + 9, rows[select].icon, c->bar);
        label(end + 15, ROW_Y + 35, select == GAME_PICTURE ? picture : rows[select].detail,
              MENU_RIGHT, ui_icons[rows[select].icon].colour, c->bg);
    }
    label(40, 205, note ? note : "A  Select     B / Dial  Back", LCD_W - 40, DIM, c->bg);
}

bool game_menu_pressed(struct game_menu_button *button)
{
    bool down = gpio_get(PIN_WHEEL_PUSH);
    if (!down && !button->down)
        return false;
    uint32_t now = millis();
    if (!button->down) {
        button->since = now;
        button->down = true;
    } else if (!down || now - button->since >= 60) {
        button->down = false;
        return down || now - button->since >= 15;
    }
    return false;
}

static int raw_key(void)
{
    return gpio_get(PIN_WHEEL_PUSH) ? KEY_B : key_ladder(adc_read(ADC_KEYS));
}

static void release_keys(void)
{
    for (;;) {
        while (raw_key() != KEY_NONE) {
            wdt_kick();
            mdelay(5);
        }
        mdelay(10);
        if (raw_key() == KEY_NONE)
            return;
    }
}

enum game_action game_menu_run(const struct game_menu *menu, int (*script)(void))
{
    enum game_action result = GAME_RESUME;
    unsigned select = 0;
    int last = KEY_NONE;
    bool confirm = false;
    const char *note = NULL;
    /* Park DMA on silence while the emulated CPU and its audio clocks wait. */
    if (audio.on) {
        audio_stream_align(audio.ring_size - 8);
        audio_zero_ahead(8);
    }
    draw(menu, select, note);
    if (!script)
        release_keys();

    for (;;) {
        wdt_kick();
        int key = script ? script() : raw_key();
        if (!script) {
            mdelay(10);
            if (key != raw_key() || key == KEY_GAP || key == last)
                continue;
            last = key;
        }
        if (key == KEY_B)
            break;
        if (key != KEY_UP && key != KEY_DOWN && key != KEY_A)
            continue;

        bool second = confirm;
        confirm = false;
        note = NULL;
        if (key == KEY_UP)
            select = (select + ROW_COUNT - 1) % ROW_COUNT;
        else if (key == KEY_DOWN)
            select = (select + 1) % ROW_COUNT;
        else if (select == GAME_RESUME)
            break;
        else if (select == GAME_PICTURE) {
            if (menu->picture)
                menu->picture(true);
            else
                note = "Picture is set to Fit";
        } else if ((select == GAME_RESTART || select == GAME_LOAD_STATE) && !second) {
            confirm = true;
            note = select == GAME_RESTART ? "Press A again to restart" : "Press A again to load state";
        } else if (select == GAME_LEAVE && second) {
            result = GAME_LEAVE;
            break;
        } else {
            note = menu->activate((enum game_action)select);
            if (!note && (select == GAME_RESTART || select == GAME_LEAVE || select == GAME_LOAD_STATE)) {
                result = (enum game_action)select;
                break;
            }
            if (select == GAME_LEAVE) {
                confirm = true;
                note = "Save failed. A again to leave.";
            }
        }
        draw(menu, select, note);
    }
    if (!script)
        release_keys();
    return result;
}
