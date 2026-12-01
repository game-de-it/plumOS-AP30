/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors
 *
 * The emulator image (started by the boot shim): it has core A's RAM to itself. Data and BSS
 * (the machine's state, the save RAM, the ROM bank cache) from 0x03004000, 368 KiB; code from
 * 0x03060000 up to the shim at 0x0309C000, 240 KiB. */
MEMORY
{
    CODE (rx)  : ORIGIN = 0x03060000, LENGTH = 0x3C000
    RAM  (rwx) : ORIGIN = 0x03004000, LENGTH = 0x5C000
    HIGHROM (rw) : ORIGIN = 0x01000000, LENGTH = 0x48000 /* ends at the audio ring */
}

ENTRY(Reset_Handler)
_estack = 0x03004000;

SECTIONS
{
    .text : {
        nes_state_code_start = .;
        KEEP(*(.text.reset))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
        nes_state_code_end = .;
    } > CODE

    .data : {
        _sdata = .;
        KEEP(*(.vectors))
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > CODE
    _sidata = LOADADDR(.data);

    .bss (NOLOAD) : {
        _sbss = .;
        *(.bss.mapper_pointers)
        . = ALIGN(4);
        nes_mapper_state_start = .;
        *libnescore.a:map*.c.obj(.bss*)
        *libnescore.a:bank_registers.c.obj(.bss*)
        *libnescore.a:discrete.c.obj(.bss*)
        *libnescore.a:txc.c.obj(.bss*)
        *libnescore.a:vrc6_audio.c.obj(.bss*)
        nes_mapper_state_end = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    high_bank_mem = ORIGIN(HIGHROM);

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) }
}
