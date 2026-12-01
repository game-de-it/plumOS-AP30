/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef ROM_KEY_H
#define ROM_KEY_H

#include <stdint.h>

#define ROM_KEY_SIZE 19

struct rom_key {
    uint32_t cluster, size;
    char folder;
};

/* Pass an SD directory entry's identity through the small boot argument.
 * A key cannot be mistaken for a ROM filename because it has no extension. */
static inline void rom_key_format(char out[ROM_KEY_SIZE], char folder, uint32_t cluster, uint32_t size)
{
    static const char hex[] = "0123456789abcdef";
    out[0] = '@';
    out[1] = folder;
    for (unsigned i = 0; i < 8; i++) {
        unsigned shift = (7 - i) * 4;
        out[2 + i] = hex[(cluster >> shift) & 15];
        out[10 + i] = hex[(size >> shift) & 15];
    }
    out[18] = 0;
}

static inline int rom_key_parse(const char *s, struct rom_key *key)
{
    if (!s || s[0] != '@' || (s[1] != 'R' && s[1] != 'N' && s[1] != 'G'))
        return 0;
    key->folder = s[1];
    uint32_t fields[2] = {0, 0};
    for (unsigned i = 0; i < 16; i++) {
        unsigned c = (uint8_t)s[i + 2];
        unsigned digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 16;
        if (digit > 15)
            return 0;
        fields[i / 8] = (fields[i / 8] << 4) | digit;
    }
    if (s[18])
        return 0;
    key->cluster = fields[0];
    key->size = fields[1];
    return key->cluster >= 2 && key->size != 0;
}

#endif
