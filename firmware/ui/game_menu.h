/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef UI_GAME_MENU_H
#define UI_GAME_MENU_H

#include <stdbool.h>
#include <stdint.h>
#include "theme_data.h"

enum game_action { GAME_RESUME, GAME_PICTURE, GAME_SAVE, GAME_SAVE_STATE, GAME_LOAD_STATE, GAME_RESTART, GAME_LEAVE };

struct game_menu {
    const char *title;
    enum ui_glyph console;
    const char *(*picture)(bool change); /* NULL for a fixed Fit picture. */
    /* A successful Load State, Restart or Leave returns NULL to close the menu. */
    const char *(*activate)(enum game_action action);
};

struct game_menu_button {
    uint32_t since;
    bool down;
};

bool game_menu_pressed(struct game_menu_button *button);
/* A scripted key source can be supplied for development images. */
enum game_action game_menu_run(const struct game_menu *menu, int (*script)(void));

#endif
