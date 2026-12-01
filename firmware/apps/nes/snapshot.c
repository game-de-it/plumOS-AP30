/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include "snapshot.h"
#include "nes/nes.h"
#include "vrc7_worker.h"

/* The linker groups the mappers' mutable registers, IRQs and sound state. Runtime
 * pointers and read-only mapper descriptors stay outside this section. */
extern uint8_t nes_mapper_state_start[], nes_mapper_state_end[];

struct bank_region { uint8_t *data; uint32_t size; };

static uint8_t *bank(struct state_stream *state, const struct bank_region *regions, unsigned count,
                     uint8_t *page, unsigned page_size)
{
    uint16_t id = 0;
    if (state->op == STATE_SAVE && page) {
        for (unsigned i = 0; i < count; i++) {
            uintptr_t offset = (uintptr_t)page - (uintptr_t)regions[i].data;
            if (offset < regions[i].size && !(offset % page_size)) {
                id = ((i + 1) << 12) | (offset / page_size);
                break;
            }
        }
        if (!id)
            state->ok = false;
    }
    state_value(state, &id, sizeof id);
    if (!id || !state->ok)
        return NULL;
    unsigned index = (id >> 12) - 1u, offset = (id & 0xfffu) * page_size;
    if (index >= count || offset + page_size > regions[index].size) {
        state->ok = false;
        return NULL;
    }
    return regions[index].data + offset;
}

static void banks(struct state_stream *state, nes_t *nes)
{
    const rom_t *cart = nes->cart;
    const struct bank_region prg[] = {
        {nes->mem->ram, sizeof nes->mem->ram},
        {cart->prg_ram, cart->prg_ram_banks * ROM_PRG_BANK_SIZE},
        {cart->prg_rom, cart->prg_rom_head_bytes},
        {cart->prg_rom_tail, cart->prg_rom_banks * ROM_PRG_BANK_SIZE - cart->prg_rom_head_bytes},
    };
    const struct bank_region chr[] = {
        {nes->ppu->nametab, 4 * PPU_PAGESIZE},
        {cart->chr_ram, cart->chr_ram_banks * ROM_CHR_BANK_SIZE},
        {cart->chr_rom, cart->chr_rom_banks * ROM_CHR_BANK_SIZE},
    };
    for (unsigned i = 0; i < MEM_PAGECOUNT; i++) {
        uint8_t *page = bank(state, prg, sizeof prg / sizeof prg[0], mem_getpage(i), MEM_PAGESIZE);
        if (state->ok && state->op == STATE_LOAD)
            mem_setpage(i, page);
    }
    for (unsigned i = 0; i < 12; i++) {
        uint8_t *page = bank(state, chr, sizeof chr / sizeof chr[0], ppu_getpage(i), PPU_PAGESIZE);
        if (!page)
            state->ok = false;
        if (state->ok && state->op == STATE_LOAD)
            ppu_setpage(i, page);
    }
}

void nes_snapshot(struct state_stream *state)
{
    if (!state->ok)
        return;
    nes_t *nes = nes_getptr();
    rom_t *cart = nes->cart;
    uint32_t build = nes_snapshot_build_id(), stored = build;
    state_value(state, &stored, sizeof stored);
    if (!state->ok || build != stored) {
        state->ok = false;
        return;
    }
    /* The worker performs its own validation and restoration at a sample boundary. */
    if (cart->mapper_number == 85)
        vrc7_worker_snapshot(state);
    if (!state->ok)
        return;
    banks(state, nes);
    STATE_FIELDS(state, nes, scanline, timer_func);
    STATE_FIELDS(state, nes->cpu, pc_reg, zp);
    STATE_TAIL(state, nes->cpu, int_pending);
    STATE_FIELDS(state, nes->ppu, oam, page);
    STATE_FIELDS(state, nes->ppu, nametable_rom, latchfunc);
    STATE_TAIL(state, nes->ppu, vram_accessible);
    STATE_FIELDS(state, nes->apu, rectangle, buffer);
    STATE_FIELDS(state, nes->apu, prev_sample, ext);
    STATE_TAIL(state, nes->apu, options);
    nes_input_snapshot(state);
    state_bytes(state, nes->mem->ram, sizeof nes->mem->ram);
    state_bytes(state, nes->mem->dummy, MEM_PAGESIZE);
    state_bytes(state, nes->ppu->nametab, 4 * PPU_PAGESIZE);
    state_bytes(state, cart->prg_ram, cart->prg_ram_banks * ROM_PRG_BANK_SIZE);
    state_bytes(state, cart->chr_ram, cart->chr_ram_banks * ROM_CHR_BANK_SIZE);
    state_bytes(state, nes_mapper_state_start, (uintptr_t)nes_mapper_state_end - (uintptr_t)nes_mapper_state_start);
}
