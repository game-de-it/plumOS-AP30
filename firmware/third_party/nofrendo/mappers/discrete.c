/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Small cartridge boards using one or two bank latches. */
#include "nes/nes.h"

static const ppu_mirror_t mirroring[] = {
    PPU_MIRROR_VERT, PPU_MIRROR_HORI, PPU_MIRROR_SCR0, PPU_MIRROR_SCR1,
};
static uint8 jaleco_latch, quattro_outer, quattro_inner;

static void prg_chr(unsigned prg, unsigned chr)
{
    mmc_bankrom(32, 0x8000, prg);
    mmc_bankvrom(8, 0, chr);
}

static void init32(rom_t *cart)
{
    (void)cart;
    prg_chr(0, 0);
}

static uint8 conflicted(uint32 address, uint8 value)
{
    return value & mem_getbyte(address);
}

static void cprom_write(uint32 address, uint8 value)
{
    mmc_bankchr(4, 0x1000, conflicted(address, value) & 3, CHR_RAM);
}

static void cprom_init(rom_t *cart)
{
    init32(cart);
    mmc_bankchr(4, 0, 0, CHR_RAM);
    mmc_bankchr(4, 0x1000, 0, CHR_RAM);
    ppu_setmirroring(PPU_MIRROR_VERT);
}

static void pci_write(uint32 address, uint8 value)
{
    (void)address;
    prg_chr(value & 3, (value >> 2) & 3);
}

static void jaleco_write(uint32 address, uint8 value)
{
    value = conflicted(address, value);
    unsigned rise = value & ~jaleco_latch;
    jaleco_latch = value;
    if (rise & 0x80)
        mmc_bankrom(16, 0x8000, value & 7);
    if (rise & 0x40)
        mmc_bankvrom(8, 0, value & 15);
}

static void jaleco_init(rom_t *cart)
{
    (void)cart;
    jaleco_latch = 0;
}

static void lrog_write(uint32 address, uint8 value)
{
    value = conflicted(address, value);
    mmc_bankrom(32, 0x8000, value & 15);
    mmc_bankchr(2, 0, value >> 4, CHR_ROM);
}

static void lrog_init(rom_t *cart)
{
    (void)cart;
    mmc_bankrom(32, 0x8000, 0);
    mmc_bankchr(2, 0, 0, CHR_ROM);
    for (unsigned i = 0; i < 3; i++)
        mmc_bankchr(2, 0x800 + i * 0x800, i, CHR_RAM);
    ppu_setmirroring(PPU_MIRROR_FOUR);
}

static void sunsoft_write(uint32 address, uint8 value)
{
    (void)address;
    mmc_bankrom(16, 0x8000, (value >> 4) & 7);
    mmc_bankvrom(8, 0, (value & 7) | ((value >> 4) & 8));
    ppu_setmirroring(mirroring[2 + ((value >> 3) & 1)]);
}

static void tam_init(rom_t *cart)
{
    (void)cart;
    mmc_bankrom(16, 0x8000, -1);
}

static void tam_write(uint32 address, uint8 value)
{
    static const uint8 modes[] = {2, 1, 0, 3};
    (void)address;
    mmc_bankrom(16, 0xc000, value & 15);
    ppu_setmirroring(mirroring[modes[value >> 6]]);
}

static void nina_write(uint32 address, uint8 value)
{
    if (!(address & 0x100))
        return;
    if (nes_getptr()->cart->mapper_number == 113) {
        prg_chr((value >> 3) & 7, (value & 7) | ((value >> 3) & 8));
        ppu_setmirroring(mirroring[(value & 0x80) == 0]);
    } else {
        prg_chr((value >> 3) & 1, value & 7);
    }
}

static void latch133_write(uint32 address, uint8 value)
{
    if ((address & 0x6100) == 0x4100)
        prg_chr((value >> 2) & 1, value & 3);
}

static void jf11_write(uint32 address, uint8 value)
{
    (void)address;
    prg_chr((value >> 4) & 3, value & 15);
}

static uint8 protection143(uint32 address)
{
    return (address & 0x100) ? (uint8)((~address & 0x3f) | 0x40) : 0xff;
}

static void sa0037_write(uint32 address, uint8 value)
{
    value = conflicted(address, value);
    prg_chr((value >> 3) & 1, value & 7);
}

static void bandai_write(uint32 address, uint8 value)
{
    value = conflicted(address, value);
    mmc_bankrom(16, 0x8000, (value >> 4) & 7);
    mmc_bankvrom(8, 0, value & 15);
    ppu_setmirroring(mirroring[2 + (value >> 7)]);
}

static void crazy_init(rom_t *cart)
{
    (void)cart;
    mmc_bankrom(16, 0xc000, 0);
}

static void crazy_write(uint32 address, uint8 value)
{
    (void)address;
    mmc_bankrom(16, 0xc000, value & 7);
}

static uint8 magic_read(uint32 address)
{
    (void)address;
    return 0;
}

static void magic_write(uint32 address, uint8 value)
{
    (void)value;
    prg_chr(address & 1, (address >> 1) & 7);
}

static void quattro_init(rom_t *cart)
{
    (void)cart;
    quattro_outer = quattro_inner = 0;
    mmc_bankrom(16, 0xc000, 3);
}

static void quattro_write(uint32 address, uint8 value)
{
    if (address < 0xc000)
        quattro_outer = (value >> 3) & 3;
    else
        quattro_inner = value & 3;
    mmc_bankrom(16, 0x8000, (quattro_outer << 2) | quattro_inner);
    mmc_bankrom(16, 0xc000, (quattro_outer << 2) | 3);
}

static void latch240_write(uint32 address, uint8 value)
{
    (void)address;
    prg_chr(value >> 4, value & 15);
}

static void latch241_write(uint32 address, uint8 value)
{
    (void)address;
    mmc_bankrom(32, 0x8000, value);
}

static void decathlon_write(uint32 address, uint8 value)
{
    (void)address;
    static const uint8 chr_order[8][3] = {
        {0,1,2}, {1,0,2}, {0,2,1}, {2,0,1}, {2,1,0}, {1,2,0}, {0,1,2}, {0,1,2},
    };
    unsigned mode = (value >> 4) & 7;
    if (value & 8) {
        unsigned bank = 0;
        for (unsigned i = 0; i < 3; i++)
            bank |= ((value >> i) & 1u) << chr_order[mode][i];
        mmc_bankvrom(8, 0, mode >= 6 ? bank ^ 7u : bank);
    } else {
        unsigned bank = value & 3;
        if (mode & 2)
            bank = ((bank & 1) << 1) | (bank >> 1);
        mmc_bankrom(32, 0x8000, mode & 1 ? bank ^ 3u : bank);
    }
}

#define LATCH(id, label, start, end, initial, write) \
    mapintf_t map##id##_intf = { .number = id, .name = label, .init = initial, \
        .mem_write = {{start, end, write}} }

LATCH(13, "CPROM", 0x8000, 0xffff, cprom_init, cprom_write);
LATCH(38, "PCI 556", 0x7000, 0x7fff, init32, pci_write);
LATCH(72, "Jaleco JF-17", 0x8000, 0xffff, jaleco_init, jaleco_write);
LATCH(77, "Irem LROG017", 0x8000, 0xffff, lrog_init, lrog_write);
LATCH(89, "Sunsoft-2/3", 0x8000, 0xffff, NULL, sunsoft_write);
LATCH(97, "Irem TAM-S1", 0x8000, 0xffff, tam_init, tam_write);
LATCH(113, "HES NTD-8", 0x4100, 0x5fff, init32, nina_write);
LATCH(133, "Sachen 72008", 0x4100, 0x5fff, init32, latch133_write);
LATCH(140, "Jaleco JF-11/14", 0x6000, 0x7fff, init32, jf11_write);
LATCH(146, "Sachen 3015", 0x4100, 0x5fff, init32, nina_write);
LATCH(148, "Sachen SA-0037", 0x8000, 0xffff, init32, sa0037_write);
LATCH(152, "Bandai 74161/7432", 0x8000, 0xffff, NULL, bandai_write);
LATCH(180, "Crazy Climber", 0x8000, 0xffff, crazy_init, crazy_write);
LATCH(232, "Camerica Quattro", 0x8000, 0xffff, quattro_init, quattro_write);
LATCH(240, "Gen Ke Le Zhuan", 0x4020, 0x5fff, init32, latch240_write);
LATCH(241, "Journey to the West", 0x8000, 0xffff, init32, latch241_write);
LATCH(244, "Decathlon", 0x8000, 0xffff, init32, decathlon_write);

mapintf_t map143_intf = {
    .number = 143, .name = "Sachen 3011", .init = init32,
    .mem_read = {{0x4100, 0x5fff, protection143}},
};

mapintf_t map216_intf = {
    .number = 216, .name = "Magic Jewelry II", .init = init32,
    .mem_read = {{0x5000, 0x5000, magic_read}},
    .mem_write = {{0x8000, 0xffff, magic_write}},
};
