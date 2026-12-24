/*
 * CREF86CPU x86 instruction decoder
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

#ifndef CR86_CORE_DECODE_H
#define CR86_CORE_DECODE_H

#include <stdint.h>

#include "x86.h"

enum cr86_decode_status
{
        CR86_DECODE_OK,
        CR86_DECODE_SHORT,      /* needs more bytes but we reached limit */
        CR86_DECODE_TOOLONG,    /* longer than X86_MAX_INSN_LEN */
};

/* register kind */
enum cr86_opnd
{
        CR86_OPND_NONE,         /* nothing */
        CR86_OPND_GPR,          /* a 16- or 32-bit GR */
        CR86_OPND_GPR8,         /* a byte register */
        CR86_OPND_OTHER,        /* a segment, control, debug, x87 or vector register */
};

/* opcode map kind */
enum cr86_map
{
        CR86_MAP_1BYTE,
        CR86_MAP_0F,
        CR86_MAP_0F38,
        CR86_MAP_0F3A,
};

/* instruction structure */
struct cr86_insn
{
        uint32_t eip;
        uint8_t len;
        uint8_t bytes[X86_MAX_INSN_LEN];

        /* legacy prefixes */
        uint8_t prefixes;       /* number of prefix bytes */
        uint8_t seg;            /* the last segment override, or 0 */
        uint8_t rep;            /* the last of F2 and F3, or 0 */
        uint8_t lock;
        uint8_t opsize;         /* 66: use 16-bit operands */
        uint8_t adsize;         /* 67: use 16-bit addressing */

        uint8_t map;            /* enum cr86_map */
        uint8_t opcode;
        uint8_t opcode_pos;

        /* VEX: vex is the prefix's length (2 or 3; 4 for EVEX, which is
         * invalid), 0 without one.
         * 32-bit mode has eight registers: R, X, B are unused
         * the top bit of vvvv won't select any */
        uint8_t vex;
        uint8_t vex_w;
        uint8_t vex_l;
        uint8_t vex_pp;         /* as the prefix it stands for: 0, 66, f3 or f2 */
        uint8_t vex_vvvv;       /* the extra register operand, 0-7 */

        /* ModRM; modrm_pos is 0 if there is none */
        uint8_t modrm_pos;
        uint8_t mod, reg, rm;
        uint8_t sib_pos;        /* 0 if there is no SIB */
        uint8_t scale, index, base;
        uint8_t disp_pos;
        uint8_t disp_size;      /* 0, 1, 2 or 4 */
        int32_t disp;           /* sign-extended */

        /* immediates; imm_size for total size imm+imm2 */
        uint8_t imm_pos;
        uint8_t imm_size;
        uint8_t rel;            /* imm is a sign-extended branch displacement */
        uint32_t imm;
        uint16_t imm2;          /* enter's nesting level */

        /* what the register fields name: enum cr86_opnd. rm_opnd applies when
         * mod is 3, opreg_opnd to the register in the opcode's low 3 bits */
        uint8_t reg_opnd;
        uint8_t rm_opnd;
        uint8_t opreg_opnd;
        uint8_t vvvv_opnd;

        /* if this is TRUE - instruction failed to decode */
        uint8_t invalid;
};

int cr86_decode( struct cr86_insn *insn, const uint8_t *code, unsigned int avail, uint32_t eip );

#endif /* CR86_CORE_DECODE_H */
