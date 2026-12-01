/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
MEMORY
{
    HIGHRAM (rwx) : ORIGIN = 0x00000000, LENGTH = 0x9800
}
ENTRY(vrc7_worker_reset)
SECTIONS
{
    .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) . = ALIGN(4); } > HIGHRAM
    .data : { *(.data*) . = ALIGN(4); } > HIGHRAM
    .bss (NOLOAD) : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > HIGHRAM
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) }
}
