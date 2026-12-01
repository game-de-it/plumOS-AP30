/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors
 *
 * Game Gear uses the same cartridge high RAM and a larger local RAM region.
 * Its code starts at 0x03068000 and ends below the shim at 0x0309C000. */
MEMORY
{
    CODE (rx)  : ORIGIN = 0x03068000, LENGTH = 0x34000
    RAM  (rwx) : ORIGIN = 0x03004000, LENGTH = 0x64000
    HIGHROM (rw) : ORIGIN = 0x01000000, LENGTH = 0x48000 /* ends at the audio ring */
}

ENTRY(Reset_Handler)
_estack = 0x03004000;

SECTIONS
{
    .text : {
        KEEP(*(.text.reset))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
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
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    high_bank_mem = ORIGIN(HIGHROM);

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) }
}
