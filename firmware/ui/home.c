/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors */
/* The top-level launcher: walk under a destination and jump to open it. */
#include "home.h"
#include "app.h"
#include "eqscreen.h"
#include "lcd.h"
#include "music.h"
#include "pad.h"

enum { MUSIC, GAMES, BLUETOOTH, EQUALISER, SETTINGS, BLOCKS };
enum { FIRST_X = 36, SPACING = 56, BLOCK_W = 50, BLOCK_Y = 96, BLOCK_H = 32,
       FLOOR_Y = 181, SPRITE_W = 24, SPRITE_H = 28, TICK_MS = 25 };
static const char *const names[] = {"Music", "Games", "Bluetooth", "Equaliser", "Settings"};
static const char *const labels[] = {"Music", "Games", "BT", "EQ", "Settings"};
static const uint8_t jump_lift[] = {0, 7, 15, 22, 27, 30, 29, 27};
static const struct pad_page page;
static lv_timer_t *motion;
static int selected, position = FIRST_X, facing = 1, stride, jump = -1;

static int block_x(int block)
{
    return FIRST_X + block * SPACING;
}

static void landscape(lv_layer_t *l)
{
    static const uint8_t roof[] = {21, 35, 29, 14, 23, 32, 19, 27, 17, 35, 29, 19, 27, 24, 16};
    static const uint16_t stars[][2] = {{15,59},{74,70},{99,49},{126,64},{166,51},{223,69},{274,54}};
    pad_fill(l, 0, PAD_TOP, LCD_W, PAD_BOTTOM - PAD_TOP, 0x182437, 0);
    pad_fill(l, 0, 84, LCD_W, 54, 0x20304a, 0);
    pad_fill(l, 0, 138, LCD_W, 43, 0x2b4153, 0);
    pad_fill(l, 0, 152, LCD_W, 29, 0x3a505a, 0);
    for (unsigned i = 0; i < sizeof stars / sizeof *stars; i++)
        pad_fill(l, stars[i][0], stars[i][1], 2, 2, 0x9eb5c2, 0);

    for (unsigned i = 0; i < sizeof roof; i++) {
        int x = (int)i * 21, y = FLOOR_Y - roof[i];
        pad_fill(l, x, y, 19, roof[i], 0x26394a, 0);
        pad_fill(l, x + 3, y - 3, 9, 3, 0x26394a, 0);
        if (roof[i] > 23)
            pad_fill(l, x + 5, y + 5, 3, 2, 0x8c7468, 0);
    }

    pad_fill(l, 0, FLOOR_Y, LCD_W, PAD_BOTTOM - FLOOR_Y, 0x182733, 0);
    pad_fill(l, 0, FLOOR_Y, LCD_W, 3, 0x73a8a1, 0);
    pad_fill(l, 0, FLOOR_Y + 3, LCD_W, 5, 0x3b6268, 0);
    for (int x = 2; x < LCD_W; x += 16)
        pad_fill(l, x, FLOOR_Y + 4, 2, 4, 0x243e48, 0);
    for (int x = 5; x < LCD_W; x += 24)
        pad_fill(l, x, FLOOR_Y + 13, 13, 2, 0x2b414a, 0);
}

static void brick(lv_layer_t *l, int block)
{
    bool active = block == selected;
    int x = block_x(block) - BLOCK_W / 2;
    int y = BLOCK_Y - (active && jump >= 4 ? 4 : 0);
    uint32_t edge = active ? 0xffce81 : 0xcf8a75;
    uint32_t face = active ? 0xa95e30 : 0x754648;
    uint32_t joint = active ? 0x70391f : 0x4a313d;

    pad_fill(l, x + 2, y + 4, BLOCK_W, BLOCK_H, 0x111b2a, 0);
    pad_fill(l, x, y, BLOCK_W, BLOCK_H, joint, 0);
    pad_fill(l, x + 2, y + 2, BLOCK_W - 4, BLOCK_H - 5, face, 0);
    pad_fill(l, x + 2, y + 2, BLOCK_W - 4, 2, edge, 0);
    pad_fill(l, x + 2, y + 8, BLOCK_W - 4, 1, joint, 0);
    pad_fill(l, x + 2, y + 24, BLOCK_W - 4, 1, joint, 0);
    pad_fill(l, x + 15, y + 4, 2, 4, joint, 0);
    pad_fill(l, x + 33, y + 4, 2, 4, joint, 0);
    pad_fill(l, x + 24, y + 25, 2, 4, joint, 0);
    const lv_font_t *font = &ap30_font_12;
    pad_text(l, font, 0xffefd7, x, y + 9, BLOCK_W, labels[block], LV_TEXT_ALIGN_CENTER);

    if (active) {
        int center = block_x(block);
        pad_fill(l, center - 5, BLOCK_Y - 16, 10, 2, edge, 0);
        pad_fill(l, center - 3, BLOCK_Y - 14, 6, 2, edge, 0);
        pad_fill(l, center - 1, BLOCK_Y - 12, 2, 2, edge, 0);
    }
}

static void robot(lv_layer_t *l)
{
    /* An original 12-by-14 sprite. Each cell is two LCD pixels. */
    static const char head[][13] = {
        "......4.....",
        "......64....",
        "..11111111..",
        ".1222222221.",
        ".1233333321.",
        ".1234656321.",
        ".1234443321.",
        ".1222222221.",
        "..11555511..",
        ".1155555511.",
        "115122151111",
    };
    static const char feet[][3][13] = {
        {".1112212111.", "..111.111...", "..111.111..."},
        {"..1122111...", ".111...111..", "111.....111."},
        {"...1122111..", "....111111..", ".....11111.."},
    };
    static const uint32_t colors[] = {0, 0x101929, 0xf4d498, 0x274554, 0x61d2c4, 0xbd6e52, 0xffffdd};
    int pose = jump > 0 ? 2 : stride % 2;
    int lift = jump > 0 ? jump_lift[jump] : 0;
    int x = position - SPRITE_W / 2, y = FLOOR_Y - SPRITE_H - lift;
    for (int row = 0; row < SPRITE_H / 2; row++) {
        const char *line = row < 11 ? head[row] : feet[pose][row - 11];
        for (int col = 0; col < SPRITE_W / 2;) {
            char color = line[col];
            int end = col + 1;
            while (end < SPRITE_W / 2 && line[end] == color)
                end++;
            if (color != '.') {
                int left = facing > 0 ? col : SPRITE_W / 2 - end;
                pad_fill(l, x + left * 2, y + row * 2, (end - col) * 2, 2, colors[color - '0'], 0);
            }
            col = end;
        }
    }
}

static void paint(lv_layer_t *l)
{
    landscape(l);
    for (int i = 0; i < BLOCKS; i++)
        brick(l, i);
    robot(l);

    const lv_font_t *font = &ap30_font_12;
    if (selected == MUSIC) {
        char label[24];
        lv_snprintf(label, sizeof label, "%u songs", (unsigned)app_song_count());
        pad_text(l, font, 0xc9d8df, 12, 52, LCD_W - 24, label, LV_TEXT_ALIGN_CENTER);
    } else if (selected == BLUETOOTH || selected == EQUALISER)
        pad_text(l, font, 0xc9d8df, 12, 52, LCD_W - 24, names[selected], LV_TEXT_ALIGN_CENTER);
}

static void stop(void)
{
    if (motion) {
        lv_timer_delete(motion);
        motion = NULL;
    }
    position = block_x(selected);
    stride = 0;
    jump = -1;
}

static void open_block(void)
{
    switch (selected) {
    case MUSIC: music_open_menu(); break;
    case GAMES: app_open_games(); break;
    case BLUETOOTH: app_open_bluetooth(); break;
    case EQUALISER:
        if (app_eq)
            eqs_show();
        else
            pad_message("Not in this build");
        break;
    case SETTINGS: app_open_settings(); break;
    }
}

static void animate(lv_timer_t *timer)
{
    (void)timer;
    if (!pad_visible() || pad_top() != &page) {
        stop();
        return;
    }

    int prior = position;
    int dest = block_x(selected);
    if (position != dest) {
        int remaining = dest - position;
        facing = remaining < 0 ? -1 : 1;
        position += remaining < -14 ? -14 : remaining > 14 ? 14 : remaining;
        stride = position == dest ? 0 : stride + 1;
    } else if (jump >= 0) {
        jump++;
        if (jump == (int)sizeof jump_lift) {
            stop();
            /* Also clear the jumped pose when a destination cannot open. */
            pad_redraw();
            open_block();
            return;
        }
    }
    int left = (prior < position ? prior : position) - SPRITE_W / 2;
    int right = (prior > position ? prior : position) + SPRITE_W / 2;
    if (jump > 0)
        pad_redraw_area(dest - BLOCK_W / 2, BLOCK_Y - 5, dest + BLOCK_W / 2 + 2, FLOOR_Y - 1);
    else
        pad_redraw_area(left, FLOOR_Y - SPRITE_H, right, FLOOR_Y - 1);
    if (position == dest && jump < 0)
        stop();
}

static void start_motion(void)
{
    if (!motion)
        motion = lv_timer_create(animate, TICK_MS, NULL);
    if (!motion) {
        bool enter = jump >= 0;
        stop();
        pad_redraw();
        if (enter)
            open_block();
    }
}

static int key(uint32_t k)
{
    switch (k) {
    case LV_KEY_LEFT:
    case LV_KEY_RIGHT: {
        int next = selected + (k == LV_KEY_LEFT ? -1 : 1);
        if (jump < 0 && next >= 0 && next < BLOCKS) {
            int old = selected;
            selected = next;
            int x = block_x(old < next ? old : next) - BLOCK_W / 2;
            pad_redraw_area(x, BLOCK_Y - 16, x + SPACING + BLOCK_W + 1, BLOCK_Y + BLOCK_H + 3);
            pad_redraw_area(96, 52, 199, 69); /* count or full name above the selected block */
            if (old == MUSIC || next == MUSIC)
                pad_redraw_area(0, PAD_BOTTOM, LCD_W - 1, LCD_H - 1);
            start_motion();
        }
        return 1;
    }
    case LV_KEY_ENTER:
        if (jump < 0) {
            jump = 0;
            start_motion();
        }
        return 1;
    case LV_KEY_ESC:
        if (jump >= 0) {
            stop();
            pad_redraw();
        }
        return 1;
    case LV_KEY_END:
        if (selected == MUSIC && jump < 0)
            app_shuffle_all();
        return 1;
    default:
        return 0;
    }
}

static void hints(struct pad_hints *h)
{
    h->a = "Jump";
    if (selected == MUSIC)
        h->select = PAD_I_SHUFFLE;
}

static void describe(char *out, uint32_t max)
{
    lv_snprintf(out, max, "at %s; x=%d; %s", names[selected], position,
                jump > 0 ? "jumping" : position != block_x(selected) ? "walking" : "standing");
}

static const struct pad_page page = {"home", paint, key, hints, describe, stop};

void home_push(void)
{
    pad_push(&page);
}
