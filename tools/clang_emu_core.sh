#!/bin/sh
# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors

# Use the GNU Arm Embedded ABI expected by existing Game Boy save states.
# CMake supplies the GNU compiler as the first argument.
set -eu
sysroot=$("$1" -print-sysroot)
shift

exec "${AP30_CLANG:-clang}" --target=arm-none-eabi --sysroot="$sysroot" \
    -Wno-builtin-macro-redefined \
    -D__INT_FAST16_TYPE__=int '-D__UINT_FAST16_TYPE__=unsigned int' \
    -D__INT_FAST16_MAX__=2147483647 -D__UINT_FAST16_MAX__=4294967295U \
    -D__INT_FAST8_TYPE__=int '-D__UINT_FAST8_TYPE__=unsigned int' \
    -D__INT_FAST8_MAX__=2147483647 -D__UINT_FAST8_MAX__=4294967295U \
    -fshort-enums -funsigned-char -I"$sysroot/include" "$@"
