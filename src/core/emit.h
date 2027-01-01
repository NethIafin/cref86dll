/*
 * CREF86CPU x86-64 instruction encoder
 *
 * Convert Referenced x86, a WoW64 CPU replacement library
 * for operating systems that don't allow x86 code
 *
 * Copyright (C) 2026 Andrii Yukhymchak
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#ifndef CR86_CORE_EMIT_H
#define CR86_CORE_EMIT_H

#include <stddef.h>
#include <stdint.h>

#include "x86.h"

/*
 * Code is written through one view of the memory and run from another
 * (the code cache is never writable and executable at once): rx_delta is
 * what to add to a written address to get the address it runs at.
 */
struct cr86_emit
{
        uint8_t *p;             /* where the next byte goes */
        uint8_t *end;
        intptr_t rx_delta;
        int failed;             /* out of room, or a target out of reach */
};

enum cr86_size
{
        CR86_SIZE_8,            /* byte registers 4-7 are spl, bpl, sil and dil */
        CR86_SIZE_16,
        CR86_SIZE_32,
        CR86_SIZE_64,
};

/* a memory operand: base + index * scale + disp; with neither register an
 * absolute address (not RIP-relative) */
struct cr86_mem
{
        int base;               /* enum x86_reg or X86_NOREG */
        int index;              /* enum x86_reg or X86_NOREG; never X86_RSP */
        unsigned int scale;     /* 1, 2, 4 or 8 */
        int32_t disp;
        int addr32;             /* 32-bit address size (67 prefix) */
};

/* an opcode extension in ModRM.reg (/digit) where a register would go */
#define CR86_OPEXT(n)   (0x100 | (n))

/* opcodes are given with their escape bytes, first byte most significant:
 * 0x8b, 0x0fb6, 0x0f38f0 */

void cr86_emit_init( struct cr86_emit *e, uint8_t *start, size_t size, intptr_t rx_delta );
uintptr_t cr86_emit_rx( const struct cr86_emit *e );
void cr86_emit_byte( struct cr86_emit *e, uint8_t byte );
void cr86_emit_imm( struct cr86_emit *e, uint64_t val, unsigned int size );
void cr86_emit_op_reg( struct cr86_emit *e, enum cr86_size size, unsigned int op,
        unsigned int reg, unsigned int rm );
void cr86_emit_op_mem( struct cr86_emit *e, enum cr86_size size, unsigned int op,
        unsigned int reg, const struct cr86_mem *m );
void cr86_emit_op_plusr( struct cr86_emit *e, enum cr86_size size, unsigned int op,
        unsigned int reg );
unsigned int cr86_emit_mem_rex( unsigned int reg, const struct cr86_mem *m );
void cr86_emit_modrm_mem( struct cr86_emit *e, unsigned int reg, const struct cr86_mem *m );

void cr86_emit_jmp32( struct cr86_emit *e, uintptr_t target );
void cr86_emit_jcc32( struct cr86_emit *e, unsigned int cc, uintptr_t target );
void cr86_emit_call32( struct cr86_emit *e, uintptr_t target );
uint8_t *cr86_emit_jmp8( struct cr86_emit *e );
uint8_t *cr86_emit_jcc8( struct cr86_emit *e, unsigned int cc );
uint8_t *cr86_emit_jrcxz8( struct cr86_emit *e );
void cr86_emit_fix8( struct cr86_emit *e, uint8_t *disp );

#endif /* CR86_CORE_EMIT_H */
