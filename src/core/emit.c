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

/*
 * x86-64 instruction emitter
 * Emits amd64 prefixes, REX, opcode, ModRM, SIB, displacement, immediate.
 * The size argument only adds what the operand size needs: 66 for 16 bits,
 * REX.W for 64. Instructions that are 64-bit without REX.W (push, pop,
 * call and jmp through a register) take CR86_SIZE_32.
 */

#include "emit.h"

void cr86_emit_init( struct cr86_emit *e, uint8_t *start, size_t size, intptr_t rx_delta )
{
        e->p = start;
        e->end = start + size;
        e->rx_delta = rx_delta;
        e->failed = 0;
}

/* the address the next instruction will run at */
uintptr_t cr86_emit_rx( const struct cr86_emit *e )
{
        return (uintptr_t)e->p + e->rx_delta;
}

/* emit a byte or fail because we reached end */
void cr86_emit_byte( struct cr86_emit *e, uint8_t byte )
{
        if (e->p >= e->end)
        {
                e->failed = 1;
                return;
        }
        *e->p++ = byte;
}

/* a little-endian value of size bytes */
void cr86_emit_imm( struct cr86_emit *e, uint64_t val, unsigned int size )
{
        while (size--)
        {
                cr86_emit_byte( e, val & 0xff );
                val >>= 8;
        }
}

/* same as emit byte but also lets us handle multi-byte opcodes */
static void emit_opcode( struct cr86_emit *e, unsigned int op )
{
        if (op > 0xffff) cr86_emit_byte( e, op >> 16 );
        if (op > 0xff) cr86_emit_byte( e, op >> 8 );
        cr86_emit_byte( e, op );
}

static void emit_prefixes( struct cr86_emit *e, enum cr86_size size, int addr32, unsigned int rex )
{
        if (addr32) cr86_emit_byte( e, X86_PFX_ADSIZE );
        if (size == CR86_SIZE_16) cr86_emit_byte( e, X86_PFX_OPSIZE );
        if (rex) cr86_emit_byte( e, rex );
}

/* REX for the operand size and the register in ModRM.reg */
static unsigned int rex_for_reg( enum cr86_size size, unsigned int reg )
{
        unsigned int rex = 0;

        if (size == CR86_SIZE_64) rex |= X86_REX | X86_REX_W;
        if (reg & 0x100) return rex;  /* an opcode extension */
        if (reg >= 8) rex |= X86_REX | X86_REX_R;
        if (size == CR86_SIZE_8 && reg >= 4) rex |= X86_REX;  /* spl, bpl, sil, dil */
        return rex;
}

/* op reg, rm with both operands in registers (mod 3) */
void cr86_emit_op_reg( struct cr86_emit *e, enum cr86_size size, unsigned int op,
        unsigned int reg, unsigned int rm )
{
        unsigned int rex = rex_for_reg( size, reg );

        if (rm >= 8) rex |= X86_REX | X86_REX_B;
        if (size == CR86_SIZE_8 && rm >= 4) rex |= X86_REX;
        emit_prefixes( e, size, 0, rex );
        emit_opcode( e, op );
        cr86_emit_byte( e, X86_MODRM( 3, reg, rm ) );
}

/* 1, 2, 4, 8 scale */
static unsigned int scale_bits( unsigned int scale )
{
        switch (scale)
        {
        case 2: return 1;
        case 4: return 2;
        case 8: return 3;
        default: return 0;
        }
}

/* the REX bits (X86_REX_*, without X86_REX itself) that reg in ModRM.reg
 * and the memory operand need */
unsigned int cr86_emit_mem_rex( unsigned int reg, const struct cr86_mem *m )
{
        unsigned int rex = 0;

        if (!(reg & 0x100) && reg >= 8) rex |= X86_REX_R;
        if (m->base != X86_NOREG && m->base >= 8) rex |= X86_REX_B;
        if (m->index != X86_NOREG && m->index >= 8) rex |= X86_REX_X;
        return rex;
}

/* the ModRM, SIB and displacement of reg (or an opcode extension) and [m] */
void cr86_emit_modrm_mem( struct cr86_emit *e, unsigned int reg, const struct cr86_mem *m )
{
        unsigned int mod, ss = scale_bits( m->scale );
        unsigned int index = m->index == X86_NOREG ? X86_RSP : m->index;  /* rsp: no index */

        if (m->base == X86_NOREG)
        {
                /* SIB with base 5 and mod 0: no base, disp32 */
                cr86_emit_byte( e, X86_MODRM( 0, reg, X86_RSP ) );
                cr86_emit_byte( e, X86_SIB( m->index == X86_NOREG ? 0 : ss, index, X86_RBP ) );
                cr86_emit_imm( e, (uint32_t)m->disp, 4 );
                return;
        }

        /* rbp and r13 as base need a displacement; mod 0 would mean disp32 */
        if (!m->disp && (m->base & 7) != X86_RBP) mod = 0;
        else if (m->disp >= -128 && m->disp <= 127) mod = 1;
        else mod = 2;

        /* rsp and r12 as base need a SIB; rm 4 means "SIB follows" */
        if (m->index != X86_NOREG || (m->base & 7) == X86_RSP)
        {
                cr86_emit_byte( e, X86_MODRM( mod, reg, X86_RSP ) );
                cr86_emit_byte( e, X86_SIB( m->index == X86_NOREG ? 0 : ss, index, m->base ) );
        }
        else cr86_emit_byte( e, X86_MODRM( mod, reg, m->base ) );

        if (mod == 1) cr86_emit_byte( e, m->disp );
        else if (mod == 2) cr86_emit_imm( e, (uint32_t)m->disp, 4 );
}

/* op reg, [m] */
void cr86_emit_op_mem( struct cr86_emit *e, enum cr86_size size, unsigned int op,
        unsigned int reg, const struct cr86_mem *m )
{
        unsigned int rex = rex_for_reg( size, reg ), bits = cr86_emit_mem_rex( reg, m );

        if (bits) rex |= X86_REX | bits;
        emit_prefixes( e, size, m->addr32, rex );
        emit_opcode( e, op );
        cr86_emit_modrm_mem( e, reg, m );
}

/* an opcode whose low 3 bits name a register (push, pop, mov reg,imm, bswap)
 * Way simpler than what we have above
 */
void cr86_emit_op_plusr( struct cr86_emit *e, enum cr86_size size, unsigned int op,
        unsigned int reg )
{
        unsigned int rex = 0;

        if (size == CR86_SIZE_64) rex |= X86_REX | X86_REX_W;
        if (reg >= 8) rex |= X86_REX | X86_REX_B;
        if (size == CR86_SIZE_8 && reg >= 4) rex |= X86_REX;
        emit_prefixes( e, size, 0, rex );
        emit_opcode( e, op | (reg & 7) );
}

/* the rel32 of a branch whose opcode has been written */
static void emit_rel32( struct cr86_emit *e, uintptr_t target )
{
        intptr_t rel = (intptr_t)(target - (cr86_emit_rx( e ) + 4));

        if (rel != (int32_t)rel)
        {
                e->failed = 1;
                rel = 0;
        }
        cr86_emit_imm( e, (uint32_t)rel, 4 );
}

void cr86_emit_jmp32( struct cr86_emit *e, uintptr_t target )
{
        cr86_emit_byte( e, X86_OP_JMP_REL32 );
        emit_rel32( e, target );
}

void cr86_emit_jcc32( struct cr86_emit *e, unsigned int cc, uintptr_t target )
{
        cr86_emit_byte( e, X86_ESC_0F );
        cr86_emit_byte( e, X86_OP_JCC_REL32_B | cc );
        emit_rel32( e, target );
}

void cr86_emit_call32( struct cr86_emit *e, uintptr_t target )
{
        cr86_emit_byte( e, X86_OP_CALL_REL32 );
        emit_rel32( e, target );
}

/* the rel8 of a forward branch, filled in by cr86_emit_fix8 */
static uint8_t *emit_rel8_slot( struct cr86_emit *e )
{
        uint8_t *slot = e->p;

        cr86_emit_byte( e, 0 );
        return e->failed ? NULL : slot;
}

uint8_t *cr86_emit_jmp8( struct cr86_emit *e )
{
        cr86_emit_byte( e, X86_OP_JMP_REL8 );
        return emit_rel8_slot( e );
}

uint8_t *cr86_emit_jcc8( struct cr86_emit *e, unsigned int cc )
{
        cr86_emit_byte( e, X86_OP_JCC_REL8_B | cc );
        return emit_rel8_slot( e );
}

/* jump if rcx is 0
 * leaves the flags alone */
uint8_t *cr86_emit_jrcxz8( struct cr86_emit *e )
{
        cr86_emit_byte( e, 0xe3 );
        return emit_rel8_slot( e );
}

/* point a forward rel8 branch at the next instruction */
void cr86_emit_fix8( struct cr86_emit *e, uint8_t *slot )
{
        ptrdiff_t rel;

        if (!slot) return;
        rel = e->p - (slot + 1);

        /* too far */
        if (rel > 127) e->failed = 1;
        else *slot = rel;
}
