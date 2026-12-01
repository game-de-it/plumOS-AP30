/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

static uint8 x1_chr[6], x1_access[3];
static unsigned x1_flip;

static void x1_sync(void)
{
    for (unsigned i = 0; i < 2; i++)
        mmc_bankvrom(2, (i * 0x800) ^ x1_flip, x1_chr[i] >> 1);
    for (unsigned i = 2; i < 6; i++)
        mmc_bankvrom(1, (0x1000 + (i - 2) * 0x400) ^ x1_flip, x1_chr[i]);
}

static bool x1_ram_enabled(unsigned address)
{
    static const uint8 keys[] = {0xca, 0x69, 0x84};
    unsigned slot = (address - 0x6000) >> 11;
    return x1_access[slot] == keys[slot];
}

static uint8 x1_ram_read(uint32 address)
{
    return x1_ram_enabled(address) ? nes_getptr()->cart->prg_ram[address - 0x6000] : 0xff;
}

static void x1_ram_write(uint32 address, uint8 value)
{
    if (x1_ram_enabled(address))
        nes_getptr()->cart->prg_ram[address - 0x6000] = value;
}

static void x1_write(uint32 address, uint8 value)
{
    unsigned reg = address & 15;
    if (reg < 6) {
        x1_chr[reg] = value;
        x1_sync();
    } else if (reg == 6) {
        ppu_setmirroring(value & 1 ? PPU_MIRROR_VERT : PPU_MIRROR_HORI);
        x1_flip = value & 2 ? 0x1000 : 0;
        x1_sync();
    } else if (reg < 10) {
        x1_access[reg - 7] = value;
    } else if (reg < 13) {
        mmc_bankrom(8, 0x8000 + (reg - 10) * 0x2000, value >> 2);
    }
}

static void x1_init(rom_t *cart)
{
    (void)cart;
    memset(x1_access, 0, sizeof x1_access);
    memset(x1_chr, 0, sizeof x1_chr);
    x1_flip = 0;
    for (unsigned p = 0x6000; p < 0x8000; p += MEM_PAGESIZE)
        mem_setpage(p >> MEM_PAGESHIFT, MEM_PAGE_NOT_MAPPED);
    x1_sync();
}

mapintf_t map82_intf = {
    .number = 82, .name = "Taito X1-017", .init = x1_init,
    .mem_read = {{0x6000, 0x73ff, x1_ram_read}},
    .mem_write = {{0x6000, 0x73ff, x1_ram_write}, {0x7ef0, 0x7eff, x1_write}},
};

static uint8 ntdec_bank[8], ntdec_reg, ntdec_chr_high;

static void ntdec_sync(void)
{
    for (unsigned i = 0; i < 2; i++) {
        mmc_bankrom(8, 0x8000 + i * 0x2000, ntdec_bank[i]);
        mmc_bankvrom(2, i * 0x800, ntdec_bank[2 + i] >> 1);
    }
    for (unsigned i = 4; i < 8; i++) {
        unsigned bank = ntdec_bank[i] | (((ntdec_chr_high >> i) & 1) << 8);
        mmc_bankvrom(1, i * 0x400, bank);
    }
}

static void ntdec_write(uint32 address, uint8 value)
{
    switch (address & 0xe001) {
    case 0x8000:
        ntdec_reg = value & 7;
        break;
    case 0xa000:
        ntdec_bank[ntdec_reg] = value;
        ntdec_sync();
        break;
    case 0xc000:
        ntdec_chr_high = value;
        ntdec_sync();
        break;
    case 0xe000:
        ppu_setmirroring(value & 1 ? PPU_MIRROR_HORI : PPU_MIRROR_VERT);
        break;
    }
}

static void ntdec_init(rom_t *cart)
{
    (void)cart;
    memset(ntdec_bank, 0, sizeof ntdec_bank);
    ntdec_reg = ntdec_chr_high = 0;
    ntdec_sync();
    ppu_setmirroring(PPU_MIRROR_VERT);
}

mapintf_t map112_intf = {
    .number = 112, .name = "NTDEC", .init = ntdec_init,
    .mem_write = {{0x8000, 0xffff, ntdec_write}},
};

static uint16 daou_chr[8];

static void daou_write(uint32 address, uint8 value)
{
    unsigned reg = address & 31;
    if (reg < 16) {
        unsigned slot = (reg & 3) | ((reg >> 1) & 4);
        unsigned shift = (reg & 4) ? 8 : 0;
        daou_chr[slot] = (daou_chr[slot] & ~(0xffu << shift)) | (value << shift);
        mmc_bankvrom(1, slot * 0x400, daou_chr[slot]);
    } else if (reg == 16) {
        mmc_bankrom(16, 0x8000, value);
    } else if (reg == 20) {
        ppu_setmirroring(value & 1 ? PPU_MIRROR_HORI : PPU_MIRROR_VERT);
    }
}

static void daou_init(rom_t *cart)
{
    (void)cart;
    memset(daou_chr, 0, sizeof daou_chr);
    ppu_setmirroring(PPU_MIRROR_SCR0);
}

mapintf_t map156_intf = {
    .number = 156, .name = "Daou Infosys", .init = daou_init,
    .mem_write = {{0xc000, 0xc014, daou_write}},
};

static uint8 sachen_reg, sachen_data[8];

static void sachen_sync(void)
{
    unsigned chr_bank = nes_getptr()->cart->mapper_number == 150 ?
        ((sachen_data[4] & 1) << 2) | (sachen_data[6] & 3) :
        (sachen_data[2] & 1) | ((sachen_data[4] & 1) << 1) | ((sachen_data[6] & 3) << 2);
    mmc_bankrom(32, 0x8000, sachen_data[5] & 3);
    mmc_bankvrom(8, 0, chr_bank);

    static const ppu_mirror_t modes[] = {
        PPU_MIRROR_SCR0, PPU_MIRROR_HORI, PPU_MIRROR_VERT, PPU_MIRROR_SCR0,
    };
    unsigned layout = (sachen_data[7] >> 1) & 3;
    ppu_setmirroring(modes[layout]);
    if (!layout)
        ppu_setnametable(3, 1);
}

static uint8 sachen_read(uint32 address)
{
    return (address & 0xc101) == 0x4101 ? 0xf8 | (sachen_data[sachen_reg] & 7) : 0xff;
}

static void sachen_write(uint32 address, uint8 value)
{
    switch (address & 0xc101) {
    case 0x4100:
        sachen_reg = value & 7;
        break;
    case 0x4101:
        sachen_data[sachen_reg] = value & 7;
        sachen_sync();
        break;
    }
}

static void sachen_init(rom_t *cart)
{
    (void)cart;
    sachen_reg = 0;
    memset(sachen_data, 0, sizeof sachen_data);
    sachen_sync();
}

#define SACHEN(id) \
    mapintf_t map##id##_intf = { .number = id, .name = "Sachen 74LS374N", .init = sachen_init, \
        .mem_read = {{0x4100, 0x7fff, sachen_read}}, .mem_write = {{0x4100, 0x7fff, sachen_write}} }

SACHEN(150);
SACHEN(243);
