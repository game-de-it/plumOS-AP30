/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef SVC_CART_SAVE_H
#define SVC_CART_SAVE_H

#include <stdbool.h>
#include <stdint.h>

struct cart_save {
    const char *prefix;
    uint32_t magic, rom_crc;
    struct {
        uint8_t *data;
        unsigned size;
    } ram[2];
    bool loaded;
};

uint32_t cart_crc32_update(uint32_t crc, const uint8_t *data, unsigned size);
void cart_save_load(struct cart_save *save, uint8_t blank);
bool cart_save_store(struct cart_save *save);

#endif
