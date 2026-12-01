/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#include "gg.h"
#include "machine_state.h"
#include "shared.h"
#include "Z80.h"

smsplus_t smsplus;
sms_t sms;
bios_t bios;
coleco_t coleco;

static Z80 cpu;
static int cpu_cycles, cpu_base, io_cycle;
static gg_draw_line_fn draw_line;
static uint8_t work_ram[8192], save_ram[GG_SRAM_BYTES];
static const uint8_t *const *banks;
enum { PAGE_SHIFT = 10, PAGE_BYTES = 1 << PAGE_SHIFT };
static const uint8_t *read_pages[0x10000 / PAGE_BYTES];
static unsigned bank_count;
static uint8_t registers[4];
static bool codemasters, save_modified;

static struct {
    uint16_t tone[3], counter[4], noise;
    unsigned stereo, level[4], latch, noise_mode, high;
    unsigned phase, divider, sample_cycles, count;
    int cycle;
    int dc[2];
    int16_t pcm[(GG_FRAME_SAMPLES + 2) * 2];
} psg;

static void map_pages(unsigned address, unsigned size, const uint8_t *source, unsigned mirror_size)
{
    for (unsigned offset = 0; offset < size; offset += PAGE_BYTES)
        read_pages[(address + offset) >> PAGE_SHIFT] = source + (offset & (mirror_size - 1));
}

static void map_bank(unsigned slot)
{
    unsigned index = registers[slot + 1];
    if (codemasters) {
        if (slot == 1)
            index &= 0x7f;
    } else if (registers[0] & 3) {
        index += (4 - (registers[0] & 3)) * 8;
    }
    map_pages(slot * GG_BANK_BYTES, GG_BANK_BYTES, banks[index % bank_count], GG_BANK_BYTES);
    if (codemasters) {
        if (slot == 2 && (registers[2] & 0x80))
            map_pages(0xa000, 0x2000, save_ram, 0x2000);
    } else if (slot == 0) {
        /* The Sega mapper leaves the interrupt vectors in the first bank. */
        read_pages[0] = banks[0];
    } else if (slot == 2 && (registers[0] & 8)) {
        map_pages(0x8000, GG_BANK_BYTES, save_ram + ((registers[0] & 4) ? 0x4000 : 0), GG_BANK_BYTES);
    }
}

static void map_system_ram(void)
{
    if (!codemasters && (registers[0] & 16))
        map_pages(0xc000, 0x4000, save_ram, 0x4000);
    else
        map_pages(0xc000, 0x4000, work_ram, sizeof work_ram);
}

static int sram_offset(unsigned address)
{
    if (codemasters)
        return address >= 0xa000 && address < 0xc000 && (registers[2] & 0x80) ? (int)(address & 8191) : -1;
    if (address >= 0x8000 && address < 0xc000 && (registers[0] & 8))
        return (int)((address & 0x3fff) | ((registers[0] & 4) ? 0x4000 : 0));
    if (address >= 0xc000 && (registers[0] & 16))
        return address & 0x3fff;
    return -1;
}

static uint8_t read_memory(void *context, uint16_t address)
{
    (void)context;
    return read_pages[address >> PAGE_SHIFT][address & (PAGE_BYTES - 1)];
}

static void write_memory(void *context, uint16_t address, uint8_t value)
{
    (void)context;
    int saved = sram_offset(address);
    if (saved >= 0) {
        if (save_ram[saved] != value) {
            save_ram[saved] = value;
            save_modified = true;
        }
    } else if (address >= 0xc000) {
        work_ram[address & 8191] = value;
    }
    if (codemasters) {
        if (address == 0 || address == 0x4000 || address == 0x8000) {
            unsigned slot = address >> 14;
            bool sram_toggled = slot == 1 && ((value ^ registers[2]) & 0x80);
            registers[slot + 1] = value;
            map_bank(slot);
            if (sram_toggled)
                map_bank(2);
        }
    } else if (address >= 0xfffc) {
        unsigned reg = address & 3;
        registers[reg] = value;
        if (reg)
            map_bank(reg - 1);
        else {
            for (unsigned slot = 0; slot < 3; slot++)
                map_bank(slot);
            map_system_ram();
        }
    }
}

static void shift_noise(void)
{
    unsigned feedback = psg.noise & 1;
    if (psg.noise_mode & 4)
        feedback ^= (psg.noise >> 3) & 1;
    psg.noise = (psg.noise >> 1) | (feedback << 15);
}

static void psg_tick(void)
{
    bool noise_from_tone = (psg.noise_mode & 3) == 3;
    for (unsigned i = 0; i < 3; i++) {
        if (psg.counter[i])
            psg.counter[i]--;
        if (!psg.counter[i]) {
            psg.counter[i] = psg.tone[i] ? psg.tone[i] : 1;
            psg.high ^= 1u << i;
            if (i == 2 && noise_from_tone && (psg.high & 4))
                shift_noise();
        }
    }
    if (!noise_from_tone && !--psg.counter[3]) {
        psg.counter[3] = 32u << (psg.noise_mode & 3);
        shift_noise();
    }
}

static void psg_sample(void)
{
    static const int volume[16] = {
        2000, 1589, 1262, 1002, 796, 632, 502, 399, 317, 252, 200, 159, 126, 100, 80, 0,
    };
    int mix[2] = {0, 0};
    for (unsigned ch = 0; ch < 4; ch++) {
        bool high = ch == 3 ? (psg.noise & 1) != 0 :
                    psg.tone[ch] <= 1 || (psg.high & (1u << ch));
        if (!high)
            continue;
        int sample = volume[psg.level[ch]];
        if (psg.stereo & (0x10u << ch))
            mix[0] += sample;
        if (psg.stereo & (1u << ch))
            mix[1] += sample;
    }
    for (unsigned side = 0; side < 2; side++) {
        int average = psg.dc[side] >> 9;
        psg.dc[side] += mix[side] - average;
        if (psg.count < GG_FRAME_SAMPLES + 2)
            psg.pcm[psg.count * 2 + side] = (int16_t)(mix[side] - average);
    }
    if (psg.count < GG_FRAME_SAMPLES + 2)
        psg.count++;
}

/* Timestamp writes against the CPU. Keep both the PSG divider and the
 * DAC sample phase continuous across scanlines and frames. */
static void psg_until(int cycle)
{
    while (psg.cycle < cycle) {
        unsigned step = (unsigned)(cycle - psg.cycle);
        if (step > psg.divider)
            step = psg.divider;
        if (step > psg.sample_cycles)
            step = psg.sample_cycles;
        psg.cycle += (int)step;
        psg.phase += step * GG_SAMPLE_RATE;
        psg.divider -= step;
        psg.sample_cycles -= step;
        if (!psg.divider) {
            psg.divider = 16;
            psg_tick();
        }
        if (!psg.sample_cycles) {
            psg.phase -= GG_CPU_HZ;
            psg.sample_cycles = (GG_CPU_HZ - psg.phase + GG_SAMPLE_RATE - 1) / GG_SAMPLE_RATE;
            psg_sample();
        }
    }
}

void psg_stereo_w(int data)
{
    psg_until(z80_get_elapsed_cycles());
    psg.stereo = (unsigned)data;
}

static void psg_write(uint8_t data)
{
    psg_until(z80_get_elapsed_cycles());
    if (data & 0x80)
        psg.latch = (data >> 4) & 7;
    unsigned channel = psg.latch >> 1;
    if (psg.latch & 1) {
        psg.level[channel] = data & 15;
    } else if (channel == 3) {
        psg.noise_mode = data & 7;
        psg.noise = 0x8000;
        psg.counter[3] = 1;
    } else if (data & 0x80) {
        psg.tone[channel] = (psg.tone[channel] & 0x3f0) | (data & 15);
    } else {
        psg.tone[channel] = (psg.tone[channel] & 15) | ((data & 63) << 4);
    }
}

int z80_get_elapsed_cycles(void)
{
    return cpu_base + (int)cpu.cycles + io_cycle;
}

void z80_set_irq_line(int line, int state)
{
    (void)line;
    z80_int(&cpu, state != 0);
}

uint8_t z80_read_unmapped(void)
{
    return 0xff;
}

static uint8_t read_port(void *context, uint16_t full_port)
{
    (void)context;
    unsigned port = full_port & 255;
    uint8_t value = 0xff;
    io_cycle = z80_in_cycle(&cpu);
    if (port <= 0x20)
        value = sio_r(port);
    else if ((port & 0xc0) == 0x40)
        value = vdp_counter_read(port);
    else if ((port & 0xc0) == 0x80)
        value = vdp_read(port);
    else if (port == 0xc0 || port == 0xc1 || port == 0xdc || port == 0xdd)
        value = pio_port_r(port);
    io_cycle = 0;
    return value;
}

static void write_port(void *context, uint16_t full_port, uint8_t value)
{
    (void)context;
    unsigned port = full_port & 255;
    io_cycle = z80_out_cycle(&cpu);
    if (port <= 0x20) {
        sio_w(port, value);
    } else {
        switch (port & 0xc1) {
        case 0x00: sms.memctrl = value; break;
        case 0x01: pio_ctrl_w(value); break;
        case 0x40:
        case 0x41: psg_write(value); break;
        case 0x80:
        case 0x81: gg_vdp_write(port, value); break;
        }
    }
    io_cycle = 0;
}

void gg_render_line(unsigned row, const uint8_t *indices, const uint16_t *palette)
{
    if (draw_line && row < GG_SCREEN_H)
        draw_line(row, indices, palette);
}

bool gg_init(const uint8_t *const *rom, unsigned count, uint32_t checksum, bool domestic, gg_draw_line_fn draw)
{
    if (!rom || !count || count > GG_MAX_BANKS)
        return false;

    banks = rom;
    bank_count = count;
    codemasters = checksum == 0x6caa625b || checksum == 0x5e53c7f7;
    draw_line = draw;
    save_modified = false;
    memset(work_ram, 0, sizeof work_ram);
    memset(save_ram, 0xff, sizeof save_ram);
    memset(&smsplus, 0, sizeof smsplus);
    memset(&sms, 0, sizeof sms);
    memset(&vdp, 0, sizeof vdp);
    memset(&psg, 0, sizeof psg);
    sms.wram = work_ram;
    sms.console = CONSOLE_GG;
    sms.territory = domestic ? TERRITORY_DOMESTIC : TERRITORY_EXPORT;
    sms.device[0] = sms.device[1] = DEVICE_PAD2B;
    option.spritelimit = 1;
    psg.stereo = 255;
    psg.divider = 16;
    psg.sample_cycles = (GG_CPU_HZ + GG_SAMPLE_RATE - 1) / GG_SAMPLE_RATE;
    psg.noise = 0x8000;
    for (unsigned i = 0; i < 4; i++) {
        psg.level[i] = 15;
        psg.counter[i] = 1;
    }

    registers[0] = registers[1] = 0;
    registers[2] = 1;
    registers[3] = 2;
    for (unsigned slot = 0; slot < 3; slot++)
        map_bank(slot);
    map_system_ram();

    cpu = (Z80){
        .fetch_opcode = read_memory, .fetch = read_memory, .read = read_memory,
        .write = write_memory, .in = read_port, .out = write_port,
    };
    z80_power(&cpu, true);
    cpu_cycles = cpu_base = io_cycle = 0;
    pio_init();
    pio_reset();
    render_init();
    vdp_init();
    vdp_reset();
    render_reset();
    return true;
}

unsigned gg_frame(unsigned keys, const int16_t **pcm)
{
    input.pad[0] = keys & 63;
    input.system = keys & GG_START ? INPUT_START : 0;
    psg.count = 0;
    render_mode(0);
    text_counter = 0;
    vdp.vscroll = vdp.reg[9];
    vdp.left = vdp.reg[10];
    vdp.spr_col = 0xff00;

    for (vdp.line = 0; vdp.line < vdp.lpf; vdp.line++) {
        int visible = vdp.height;
        render_line(vdp.line);
        if (vdp.line <= visible && --vdp.left < 0) {
            vdp.left = vdp.reg[10];
            vdp.hint_pending = 1;
            if (vdp.reg[0] & 0x10)
                z80_set_irq_line(0, ASSERT_LINE);
        }

        int next = (vdp.line + 1) * CYCLES_PER_LINE;
        if (cpu_cycles < next) {
            cpu_base = cpu_cycles;
            cpu_cycles += (int)z80_run(&cpu, (unsigned)(next - cpu_cycles));
        }
        if (vdp.line == visible) {
            vdp.status |= 0x80;
            vdp.vint_pending = 1;
            if (vdp.reg[1] & 0x20)
                z80_set_irq_line(0, ASSERT_LINE);
        }
    }
    psg_until(cpu_cycles);
    cpu_cycles -= GG_FRAME_CYCLES;
    psg.cycle -= GG_FRAME_CYCLES;
    *pcm = psg.pcm;
    return psg.count;
}

uint8_t *gg_sram(void)
{
    return save_ram;
}

bool gg_sram_changed(void)
{
    return save_modified;
}

void gg_state(struct state_stream *state)
{
    /* The CPU callbacks and all host pointers are installed by gg_init. */
    STATE_TAIL(state, &cpu, data);
    STATE_TAIL(state, &sms, paused);
    STATE_TAIL(state, &vdp, cram);
    state_bytes(state, vdp.vram, 0x4000);
    state_bytes(state, &bitmap.viewport, sizeof bitmap.viewport);
    state_bytes(state, registers, sizeof registers);
    state_bytes(state, work_ram, sizeof work_ram);
    state_bytes(state, save_ram, sizeof save_ram);
    state_bytes(state, &cpu_cycles, sizeof cpu_cycles);
    STATE_FIELDS(state, &psg, tone, pcm);
    gg_render_state(state);
    if (state->ok && state->op == STATE_LOAD) {
        cpu_base = cpu_cycles;
        io_cycle = 0;
        for (unsigned slot = 0; slot < 3; slot++)
            map_bank(slot);
        map_system_ram();
        uint8_t latch = sms.hlatch;
        pio_ctrl_w(sms.ioctrl);
        sms.hlatch = latch;
        save_modified = false;
    }
}
