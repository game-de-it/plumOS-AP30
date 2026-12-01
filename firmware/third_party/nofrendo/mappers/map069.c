/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

#define AUDIO_QUEUE_SIZE 256u
#define CPU_CLOCK_NUM 19687500u

static uint8 command, ram_bank, irq_control, sound_reg;
static uint16 irq_counter;
static uint32 irq_time;
static bool irq_asserted;
#if NES_VRC6_PROFILE
static uint32 audio_writes, audio_dropped, audio_active;

void sunsoft5b_statistics(uint32 *writes, uint32 *dropped, uint32 *active)
{
    *writes = audio_writes;
    *dropped = audio_dropped;
    *active = audio_active;
}
#endif

static struct sound_event {
    uint32 cycle;
    uint8 reg, value;
} events[AUDIO_QUEUE_SIZE];

static struct {
    unsigned read, write, divider, fraction, prescaler;
    unsigned tone_counter[3], tone_high, noise_counter, noise_lfsr;
    unsigned env_counter, env_step, attack;
    uint32 sample_time, chip_time;
    uint8 reg[14];
    int dc;
    bool hold;
} sound;

static void clock_psg(unsigned cycles)
{
    unsigned clocks = cycles + sound.prescaler;
    sound.prescaler = clocks & 15;
    for (unsigned tick = 0; tick < clocks / 16; tick++) {
        for (unsigned i = 0; i < 3; i++) {
            unsigned period = sound.reg[2 * i] | ((sound.reg[2 * i + 1] & 15) << 8);
            if (++sound.tone_counter[i] >= period) {
                sound.tone_counter[i] = 0;
                sound.tone_high ^= 1u << i;
            }
        }

        unsigned period = sound.reg[6] & 31;
        if (++sound.noise_counter >= 2 * (period ? period : 1)) {
            sound.noise_counter = 0;
            unsigned feedback = (sound.noise_lfsr ^ (sound.noise_lfsr >> 3)) & 1;
            sound.noise_lfsr = (sound.noise_lfsr >> 1) | (feedback << 16);
        }

        period = sound.reg[11] | (sound.reg[12] << 8);
        if (!sound.hold && ++sound.env_counter >= period) {
            sound.env_counter = 0;
            if (sound.env_step) {
                sound.env_step--;
            } else {
                unsigned shape = sound.reg[13];
                if (!(shape & 8)) {
                    sound.attack = 0;
                    sound.hold = true;
                } else {
                    if (shape & 2)
                        sound.attack ^= 31;
                    sound.hold = (shape & 1) != 0;
                    if (!sound.hold)
                        sound.env_step = 31;
                }
            }
        }
    }
}

static void apply_audio_write(unsigned reg, uint8 value)
{
    sound.reg[reg] = value;
    if (reg == 13) {
        sound.env_step = 31;
        sound.attack = value & 4 ? 31 : 0;
        sound.env_counter = 0;
        sound.hold = false;
    }
}

static int audio_sample(void)
{
    unsigned scaled = sound.fraction + CPU_CLOCK_NUM;
    unsigned cycles = scaled / sound.divider;
    sound.fraction = scaled - cycles * sound.divider;
    sound.sample_time += cycles;
    while (sound.read != sound.write) {
        const struct sound_event *e = &events[sound.read & (AUDIO_QUEUE_SIZE - 1)];
        if ((int32)(e->cycle - sound.sample_time) > 0)
            break;
        if ((int32)(e->cycle - sound.chip_time) > 0) {
            clock_psg(e->cycle - sound.chip_time);
            sound.chip_time = e->cycle;
        }
        apply_audio_write(e->reg, e->value);
        sound.read++;
    }
    clock_psg(sound.sample_time - sound.chip_time);
    sound.chip_time = sound.sample_time;

    /* YM2149 envelope levels are approximately 1.5 dB apart. */
    static const uint16 level[32] = {
        0, 0, 11, 13, 15, 18, 21, 25, 30, 36, 43, 51, 61, 72, 86, 102,
        121, 144, 171, 203, 241, 286, 340, 404, 480, 571, 678, 806, 958, 1139, 1353, 1608,
    };
    unsigned mix = sound.reg[7];
    unsigned noise = (sound.noise_lfsr & 1) ? 7 : 0;
    unsigned gates = (mix | sound.tone_high) & ((mix >> 3) | noise);
    int sample = 0;
    for (unsigned i = 0; i < 3; i++) {
        if (!(gates & (1u << i)))
            continue;
        unsigned volume = sound.reg[8 + i];
        unsigned index = volume & 16 ? sound.env_step ^ sound.attack : ((volume & 15) << 1) | 1;
        sample += level[index];
    }
#if NES_VRC6_PROFILE
    audio_active += sample != 0;
#endif
    sound.dc += sample - (sound.dc >> 9);
    return sample - (sound.dc >> 9);
}

static void reset_audio(void)
{
    memset(&sound, 0, sizeof sound);
    sound.noise_lfsr = 1;
    sound.divider = (unsigned)nes_getptr()->apu->sample_rate * 11;
    sound.chip_time = sound.sample_time = nes6502_getcycles();
}

static void irq_sync(void)
{
    uint32 now = nes6502_getcycles();
    unsigned elapsed = now - irq_time;
    irq_time = now;
    if (irq_control & 0x80) {
        if ((irq_control & 1) && elapsed > irq_counter && !irq_asserted) {
            irq_asserted = true;
            nes6502_mapper_irq(true);
        }
        irq_counter -= (uint16)elapsed;
    }
}

static unsigned irq_budget(unsigned max)
{
    unsigned until = (unsigned)irq_counter + 1;
    return !irq_asserted && (irq_control & 0x81) == 0x81 && until < max ? until : max;
}

static void bank_low(uint8 value)
{
    ram_bank = value;
    if ((value & 0xc0) == 0x40) {
        for (unsigned p = 0x6000; p < 0x8000; p += MEM_PAGESIZE)
            mem_setpage(p >> MEM_PAGESHIFT, MEM_PAGE_NOT_MAPPED);
    } else {
        mmc_bankprg(8, 0x6000, value & 0x3f, value & 0x40 ? PRG_RAM : PRG_ROM);
    }
}

static void write_ram(uint32 address, uint8 value)
{
    if ((ram_bank & 0xc0) == 0xc0) {
        uint8 *p = mem_getpage(address >> MEM_PAGESHIFT);
        if (p != MEM_PAGE_NOT_MAPPED)
            p[address & (MEM_PAGESIZE - 1)] = value;
    }
}

static void write_parameter(uint8 value)
{
    static const ppu_mirror_t mirrors[] = {
        PPU_MIRROR_VERT, PPU_MIRROR_HORI, PPU_MIRROR_SCR0, PPU_MIRROR_SCR1,
    };
    if (command < 8)
        mmc_bankvrom(1, command * 0x400, value);
    else if (command == 8)
        bank_low(value);
    else if (command < 12)
        mmc_bankrom(8, 0x8000 + (command - 9) * 0x2000, value & 0x3f);
    else if (command == 12)
        ppu_setmirroring(mirrors[value & 3]);
    else {
        irq_sync();
        if (command == 13) {
            irq_control = value;
            irq_asserted = false;
            nes6502_mapper_irq(false);
        } else if (command == 14) {
            irq_counter = (irq_counter & 0xff00) | value;
        } else {
            irq_counter = (irq_counter & 0x00ff) | ((uint16)value << 8);
        }
    }
}

static void map_write(uint32 address, uint8 value)
{
    switch (address >> 13) {
    case 4: command = value & 15; break;
    case 5: write_parameter(value); break;
    case 6: sound_reg = value; break;
    case 7:
        if (sound_reg >= sizeof sound.reg)
            break;
#if NES_VRC6_PROFILE
        audio_writes++;
#endif
        if (sound.write - sound.read < AUDIO_QUEUE_SIZE) {
            struct sound_event *e = &events[sound.write++ & (AUDIO_QUEUE_SIZE - 1)];
            *e = (struct sound_event){nes6502_getcycles(), sound_reg, value};
        }
#if NES_VRC6_PROFILE
        else {
            audio_dropped++;
        }
#endif
        break;
    }
}

static void map_init(rom_t *cart)
{
    (void)cart;
    static const apuext_t audio = {reset_audio, audio_sample};
#if NES_VRC6_PROFILE
    audio_writes = audio_dropped = audio_active = 0;
#endif
    command = sound_reg = irq_control = 0;
    irq_counter = 0;
    irq_asserted = false;
    irq_time = nes6502_getcycles();
    bank_low(0);
    reset_audio();
    apu_setext(&audio);
}

mapintf_t map69_intf = {
    .number = 69, .name = "Sunsoft FME-7/5B", .init = map_init,
    .cycle_budget = irq_budget, .clock = irq_sync,
    .mem_write = {{0x6000, 0x7fff, write_ram}, {0x8000, 0xffff, map_write}},
};
