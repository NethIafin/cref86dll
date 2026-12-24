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

/* ModRM and SIB fields */
#define X86_MODRM_MOD(b)        ((b) >> 6)
#define X86_MODRM_REG(b)        (((b) >> 3) & 7)
#define X86_MODRM_RM(b)         ((b) & 7)
#define X86_SIB_SCALE(b)        ((b) >> 6)
#define X86_SIB_INDEX(b)        (((b) >> 3) & 7)
#define X86_SIB_BASE(b)         ((b) & 7)

#endif /* CR86_CORE_X86_H */
