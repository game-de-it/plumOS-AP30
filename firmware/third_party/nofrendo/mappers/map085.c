/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Konami VRC7a (iNES mapper 85, Lagrange Point). */
#include "nes/nes.h"
#include "vrc7_worker.h"

static unsigned reg_select;
static bool fm_reset;

static struct {
    uint32 time;
    unsigned prescaler;
    uint8 latch, counter;
    bool enabled, after_ack, cycle_mode, asserted;
} irq;

static void fm_enqueue(uint8 reg, uint8 value)
{
    vrc7_worker_write(nes6502_getcycles(), reg, value);
}

static void irq_sync(void)
{
    uint32 now = nes6502_getcycles();
    unsigned delta = now - irq.time;
    irq.time = now;
    if (!irq.enabled)
        return;
    if (!irq.cycle_mode) {
        unsigned dots = irq.prescaler + delta * 3;
        delta = dots / 341;
        irq.prescaler = dots % 341;
    }
    if (delta >= 256u - irq.counter) {
        delta -= 256u - irq.counter;
        irq.counter = (uint8)(irq.latch + delta % (256u - irq.latch));
        irq.asserted = true;
    } else {
        irq.counter += (uint8)delta;
    }
    nes6502_mapper_irq(irq.asserted);
}

static unsigned irq_budget(unsigned max)
{
    if (!irq.enabled || irq.asserted)
        return max;
    unsigned until = 256u - irq.counter;
    if (!irq.cycle_mode)
        until = (until * 341 - irq.prescaler + 2) / 3;
    return until < max ? until : max;
}

static void write_register(uint32 addr, uint8 value)
{
    unsigned reg = addr & 0xf030;
    if (reg == 0x9010) {
        if (!fm_reset)
            reg_select = value & 63;
        return;
    }
    if (reg == 0x9030) {
        if (!fm_reset)
            fm_enqueue((uint8)reg_select, value);
        return;
    }

    switch (addr & 0xf010) {
    case 0x8000: mmc_bankrom(8, 0x8000, value & 63); break;
    case 0x8010: mmc_bankrom(8, 0xa000, value & 63); break;
    case 0x9000: mmc_bankrom(8, 0xc000, value & 63); break;
    case 0xa000: case 0xa010: case 0xb000: case 0xb010:
    case 0xc000: case 0xc010: case 0xd000: case 0xd010: {
        unsigned page = ((reg >> 12) - 10) * 2 + ((reg >> 4) & 1);
        mmc_bankchr(1, page * 1024, value, CHR_ANY);
        break;
    }
    case 0xe000: {
        static const ppu_mirror_t modes[] = {
            PPU_MIRROR_VERT, PPU_MIRROR_HORI, PPU_MIRROR_SCR0, PPU_MIRROR_SCR1
        };
        ppu_setmirroring(modes[value & 3]);
        bool mute = (value & 64) != 0;
        if (mute && !fm_reset)
            fm_enqueue(0xff, 0);
        fm_reset = mute;
        if (value & 128)
            mmc_bankprg(8, 0x6000, 0, PRG_RAM);
        else
            for (unsigned page = 0x6000 >> MEM_PAGESHIFT; page < 0x8000 >> MEM_PAGESHIFT; page++)
                mem_setpage(page, MEM_PAGE_NOT_MAPPED);
        break;
    }
    case 0xe010:
        irq_sync();
        irq.latch = value;
        break;
    case 0xf000:
    case 0xf010:
        irq_sync();
        irq.asserted = false;
        nes6502_mapper_irq(false);
        if (addr & 16) {
            irq.enabled = irq.after_ack;
        } else {
            irq.enabled = (value & 2) != 0;
            irq.after_ack = (value & 1) != 0;
            irq.cycle_mode = (value & 4) != 0;
            if (irq.enabled) {
                irq.counter = irq.latch;
                irq.prescaler = 0;
            }
        }
        break;
    }
}

static void clock_mapper(void)
{
    irq_sync();
    vrc7_worker_publish(nes6502_getcycles());
}

static void map_init(rom_t *cart)
{
    UNUSED(cart);
    static const apuext_t expansion = { NULL, vrc7_worker_read };
    memset(&irq, 0, sizeof irq);
    irq.time = nes6502_getcycles();
    mmc_bankrom(8, 0x8000, 0);
    mmc_bankrom(8, 0xa000, 0);
    mmc_bankrom(8, 0xc000, 0);
    mmc_bankrom(8, 0xe000, -1);
    reg_select = 0;
    fm_reset = false;
    apu_setext(&expansion);
}

mapintf_t map85_intf = {
    .number = 85,
    .name = "Konami VRC7a",
    .init = map_init,
    .cycle_budget = irq_budget,
    .clock = clock_mapper,
    .mem_write = {{0x8000, 0xffff, write_register}},
};
