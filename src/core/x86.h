/*
 * CREF86CPU x86 encoding names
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

#ifndef CR86_CORE_X86_H
#define CR86_CORE_X86_H

/* the longest instruction the CPU accepts */
#define X86_MAX_INSN_LEN        15

/* legacy prefixes */
#define X86_PFX_ES      0x26
#define X86_PFX_CS      0x2e
#define X86_PFX_SS      0x36
#define X86_PFX_DS      0x3e
#define X86_PFX_FS      0x64
#define X86_PFX_GS      0x65
#define X86_PFX_OPSIZE  0x66
#define X86_PFX_ADSIZE  0x67
#define X86_PFX_LOCK    0xf0
#define X86_PFX_REPNE   0xf2
#define X86_PFX_REP     0xf3

/* opcode escapes */
#define X86_ESC_0F      0x0f
#define X86_ESC_0F38    0x38
#define X86_ESC_0F3A    0x3a

/* VEX and EVEX prefixes; in 32-bit mode only when the next byte has mod 3,
 * else these are les, lds and bound */
#define X86_VEX3        0xc4
#define X86_VEX2        0xc5
#define X86_EVEX        0x62

/* general registers in the way Intel orders them
 * row 2 requires respective REX bit to be set
 */
enum x86_reg
{
        X86_RAX, X86_RCX, X86_RDX, X86_RBX, X86_RSP, X86_RBP, X86_RSI, X86_RDI,
        X86_R8, X86_R9, X86_R10, X86_R11, X86_R12, X86_R13, X86_R14, X86_R15,
        X86_NOREG = -1
};

/* REX prefix bits */
#define X86_REX         0x40
#define X86_REX_W       0x08    /* 64-bit operand size */
#define X86_REX_R       0x04    /* extends ModRM.reg */
#define X86_REX_X       0x02    /* extends SIB.index */
#define X86_REX_B       0x01    /* extends ModRM.rm, SIB.base or the opcode's register */

/* ModRM and SIB fields */
#define X86_MODRM_MOD(b)        ((b) >> 6)
#define X86_MODRM_REG(b)        (((b) >> 3) & 7)
#define X86_MODRM_RM(b)         ((b) & 7)
#define X86_SIB_SCALE(b)        ((b) >> 6)
#define X86_SIB_INDEX(b)        (((b) >> 3) & 7)
#define X86_SIB_BASE(b)         ((b) & 7)
#define X86_MODRM(mod, reg, rm) (((mod) << 6) | (((reg) & 7) << 3) | ((rm) & 7))
#define X86_SIB(ss, idx, base)  (((ss) << 6) | (((idx) & 7) << 3) | ((base) & 7))

/*
 * Opcodes used globally
 * *_B means base
 * *_T means last instruction with that base
 */
#define X86_OP_PUSH_B           0x50
#define X86_OP_POP_B            0x58
#define X86_OP_JCC_REL8_B       0x70
#define X86_OP_JCC_REL8_T       0x7f
#define X86_OP_ALU_EV_IZ        0x81
#define X86_OP_MOV_EV_GV        0x89
#define X86_OP_MOV_GV_EV        0x8b
#define X86_OP_LEA              0x8d
#define X86_OP_NOP              0x90
#define X86_OP_PUSHF            0x9c
#define X86_OP_POPF             0x9d
#define X86_OP_MOV_R_IV         0xb8
#define X86_OP_RET_IV           0xc2
#define X86_OP_MOV_EV_IZ        0xc7
#define X86_OP_INT3             0xcc
#define X86_OP_CALL_REL32       0xe8
#define X86_OP_JMP_REL32        0xe9
#define X86_OP_JMP_REL8         0xeb
#define X86_OP_MOV_RV_IV_B      0xb8

/*
 * Extended opcodes used globally
 * 0x0f block
 * *_B means base
 * *_T means last instruction with that base
 */
#define X86_OP_UD2              0x0b
#define X86_OP_JCC_REL32_B      0x80
#define X86_OP_JCC_REL32_T      0x8f

/* Extended opcodes as their full definition */
#define X86_OP_MOVZX_GV_EW      0x0fb7

/* Group N opcodes */
#define X86_OP_GRP5             0xff


/* Group 5 ModRM parameters */
#define X86_RM_GRP5_JMP                 4
#define X86_RM_RIP_DISP32               5
#define X86_RM_JMP_RIP_RELATIVE         X86_MODRM(0, X86_RM_GRP5_JMP, X86_RM_RIP_DISP32)

/* ALU plusreg */
#define X86_ALU_PLUSREG_AND     CR86_OPEXT(4)

#endif /* CR86_CORE_X86_H */
