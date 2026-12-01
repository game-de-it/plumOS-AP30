/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef AP30_Z80_TYPES_H
#define AP30_Z80_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t zuint8;
typedef uint16_t zuint16;
typedef uint32_t zuint32;
typedef bool zbool;
typedef char zchar;
typedef int zsint;
typedef unsigned zuint;
typedef int8_t zsint8;
typedef int16_t zsint16;

typedef size_t zusize;

typedef union {
    uint16_t uint16_value;
    uint8_t uint8_array[2];
    struct { uint8_t at_0, at_1; } uint8_values;
} ZInt16;

typedef union {
    uint32_t uint32_value;
    uint8_t uint8_array[4];
    uint16_t uint16_array[2];
    struct { uint8_t at_0, at_1, at_2, at_3; } uint8_values;
    struct { uint16_t at_0, at_1; } uint16_values;
} ZInt32;

#define Z_ALWAYS_INLINE inline __attribute__((always_inline))
#define Z_API_EXPORT
#define Z_API_IMPORT
#define Z_CAST(t) (t)
#define Z_EMPTY
#define Z_EXTERN_C_BEGIN
#define Z_EXTERN_C_END
#define Z_FALSE false
#define Z_TRUE true
#define Z_NULL NULL
#define Z_MEMBER_OFFSET(type, member) offsetof(type, member)
#define Z_UINT16(x) ((zuint16)(x))
#define Z_UINT32(x) ((zuint32)(x))
#define Z_UINT16_BIG_ENDIAN(x) __builtin_bswap16(x)
#define Z_UINT32_BIG_ENDIAN(x) __builtin_bswap32(x)
#define Z_UINT8_ROTATE_LEFT(x, n) ((zuint8)(((x) << (n)) | ((x) >> (8 - (n)))))
#define Z_UINT8_ROTATE_RIGHT(x, n) ((zuint8)(((x) >> (n)) | ((x) << (8 - (n)))))
#define Z_UNUSED(x) ((void)(x));
#define Z_USIZE(x) ((zusize)(x))
#define Z_USIZE_MAXIMUM SIZE_MAX

#endif
