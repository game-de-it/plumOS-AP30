/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include "cart_save.h"
#include "board_ap30.h"
#include "fat.h"
#include "ff.h"
#include "text.h"
#include <string.h>

struct save_header { uint32_t magic, sequence, crc; };

uint32_t cart_crc32_update(uint32_t crc, const uint8_t *data, unsigned size)
{
    while (size--) {
        crc ^= *data++;
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
    }
    return crc;
}

static void path_for(char *path, const struct cart_save *save, unsigned slot)
{
    ksnprintf(path, 32, "1:/ROMS/%s%08x.%u", save->prefix, save->rom_crc, slot);
}

static bool read_save(const struct cart_save *save, unsigned slot, struct save_header *h, bool restore)
{
    FIL file;
    char path[32];
    uint8_t sector[512];
    UINT count;
    path_for(path, save, slot);
    if (f_open(&file, path, FA_READ))
        return false;
    bool ok = !f_read(&file, h, sizeof *h, &count) && count == sizeof *h && h->magic == save->magic &&
              f_size(&file) == sizeof *h + save->ram[0].size + save->ram[1].size;
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < 2; i++) {
        for (unsigned offset = 0; ok && offset < save->ram[i].size; offset += sizeof sector) {
            unsigned size = save->ram[i].size - offset;
            if (size > sizeof sector)
                size = sizeof sector;
            ok = !f_read(&file, sector, size, &count) && count == size;
            if (ok) {
                crc = cart_crc32_update(crc, sector, size);
                if (restore)
                    memcpy(save->ram[i].data + offset, sector, size);
            }
            wdt_kick();
        }
    }
    return f_close(&file) == FR_OK && ok && ~crc == h->crc;
}

static int latest(const struct cart_save *save, struct save_header h[2])
{
    bool first = read_save(save, 0, &h[0], false);
    bool second = read_save(save, 1, &h[1], false);
    if (!first && !second)
        return -1;
    return second && (!first || (int32_t)(h[1].sequence - h[0].sequence) > 0);
}

void cart_save_load(struct cart_save *save, uint8_t blank)
{
    FATFS sd_fs;
    struct save_header h[2];
    save->loaded = false;
    if (!f_mount(&sd_fs, "1:", 1)) {
        int slot = latest(save, h);
        if (slot >= 0)
            save->loaded = read_save(save, slot, &h[slot], true) ||
                           read_save(save, slot ^ 1, &h[slot ^ 1], true);
    }
    f_mount(NULL, "1:", 0);
    if (!save->loaded) {
        for (unsigned i = 0; i < 2; i++) {
            if (save->ram[i].size)
                memset(save->ram[i].data, blank, save->ram[i].size);
        }
    }
}

static bool write_save(const struct cart_save *save, unsigned slot, const struct save_header *h)
{
    FIL file;
    char path[32];
    UINT count;
    path_for(path, save, slot);
    if (f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS))
        return false;
    bool ok = !f_write(&file, h, sizeof *h, &count) && count == sizeof *h;
    for (unsigned i = 0; ok && i < 2; i++) {
        unsigned size = save->ram[i].size;
        if (size)
            ok = !f_write(&file, save->ram[i].data, size, &count) && count == size;
    }
    return f_close(&file) == FR_OK && ok;
}

bool cart_save_store(struct cart_save *save)
{
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < 2; i++)
        crc = cart_crc32_update(crc, save->ram[i].data, save->ram[i].size);
    crc = ~crc;
    FATFS sd_fs;
    bool ok = false;
    if (!f_mount(&sd_fs, "1:", 1)) {
        struct save_header candidates[2], check;
        int previous = latest(save, candidates);
        if (previous >= 0 && candidates[previous].crc == crc) {
            ok = true;
        } else {
            unsigned slot = previous < 0 ? 1 : (unsigned)previous ^ 1;
            uint32_t sequence = previous < 0 ? 1 : candidates[previous].sequence + 1;
            struct save_header h = {save->magic, sequence, crc};
            ok = write_save(save, slot, &h) && read_save(save, slot, &check, false) &&
                 check.sequence == sequence && check.crc == crc;
        }
        if (ok)
            save->loaded = true;
    }
    f_mount(NULL, "1:", 0);
    fat_forget();
    return ok;
}
