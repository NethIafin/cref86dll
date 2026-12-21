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

/*
 * Decodes instructions of 32-bit protected mode far enough to re-encode
 * them for 64-bit mode: prefixes, opcode, ModRM, SIB, displacement and
 * immediates, and what each register field names.
 *
 * The opcode tables follow the opcode maps of the Intel SDM,
 * vol. 2, appendix A.
 */

#include <string.h>

#include "decode.h"

/* opcode's attributes */
/* packed "bit" array of this format
 * struct {
 *      unsigned imm    : 4;
 *      flag modrm      : 1;
 *      cr86_opnd reg   : 2;
 *      cr86_opnd rm    : 2;
 *      cr86_opnd opreg : 2;
 *      unsigned invalid: 1;
 *      unsigned group  : 1;
 *      unsigned pfx    : 1;
 *      unsigned modreg : 1;
 *      unsigned padding: 1;
 *      unsigned vvvv   : 2;
 * };
 */
#define D_IMM_MASK      0x000f
#define D_IB            0x0001  /* 8-bit immediate */
#define D_IW            0x0002  /* 16-bit immediate */
#define D_IZ            0x0003  /* 16- or 32-bit immediate, by operand size */
#define D_IWB           0x0004  /* 16-bit and 8-bit immediates (enter) */
#define D_AP            0x0005  /* far pointer: 16/32-bit offset, 16-bit selector */
#define D_MOFFS         0x0006  /* 16/32-bit memory offset, by address size */
#define D_JB            0x0007  /* 8-bit branch displacement */
#define D_JZ            0x0008  /* 16/32-bit branch displacement, by operand size */
#define D_MODRM         0x0010
#define D_REG(o)        ((o) << 5)      /* what ModRM.reg names */
#define D_RM(o)         ((o) << 7)      /* what ModRM.rm names when mod is 3 */
#define D_OPREG(o)      ((o) << 9)      /* what the opcode's low 3 bits name */
#define D_INVALID       0x0800  /* #UD */
#define D_GROUP         0x1000  /* ModRM.reg changes the attributes */
#define D_PFX           0x2000  /* the mandatory prefix changes the attributes */
#define D_MODREG        0x4000  /* the CPU ignores mod: always a register form */
#define D_VVVV(o)       ((o) << 16)     /* what VEX.vvvv names */

#define D_GET_REG(a)    (((a) >> 5) & 3)
#define D_GET_RM(a)     (((a) >> 7) & 3)
#define D_GET_OPREG(a)  (((a) >> 9) & 3)

/* operand forms, in the notation of the SDM's opcode maps */
#define EB_GB   (D_MODRM | D_REG(CR86_OPND_GPR8) | D_RM(CR86_OPND_GPR8))
#define EV_GV   (D_MODRM | D_REG(CR86_OPND_GPR) | D_RM(CR86_OPND_GPR))
#define GV_M    (D_MODRM | D_REG(CR86_OPND_GPR))
#define EV_SW   (D_MODRM | D_REG(CR86_OPND_OTHER) | D_RM(CR86_OPND_GPR))
#define EB      (D_MODRM | D_RM(CR86_OPND_GPR8))        /* ModRM.reg extends the opcode */
#define EV      (D_MODRM | D_RM(CR86_OPND_GPR))
#define ZB      D_OPREG(CR86_OPND_GPR8)
#define ZV      D_OPREG(CR86_OPND_GPR)
#define ESC     (D_MODRM | D_RM(CR86_OPND_OTHER))       /* x87 */

#define TRUE 1
#define FALSE 0

static const uint16_t map_1byte[256] =
{
        /* 00 add; push es; pop es */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 08 or; push cs; two-byte escape */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 10 adc; push ss; pop ss */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 18 sbb; push ds; pop ds */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 20 and; es:; daa */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 28 sub; cs:; das */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 30 xor; ss:; aaa */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 38 cmp; ds:; aas */
        EB_GB, EV_GV, EB_GB, EV_GV, D_IB, D_IZ, 0, 0,
        /* 40 inc reg */
        ZV, ZV, ZV, ZV, ZV, ZV, ZV, ZV,
        /* 48 dec reg */
        ZV, ZV, ZV, ZV, ZV, ZV, ZV, ZV,
        /* 50 push reg */
        ZV, ZV, ZV, ZV, ZV, ZV, ZV, ZV,
        /* 58 pop reg */
        ZV, ZV, ZV, ZV, ZV, ZV, ZV, ZV,
        /* 60 pusha; popa; bound; arpl; fs:; gs:; operand size; address size */
        0, 0, GV_M, EV_GV, 0, 0, 0, 0,
        /* 68 push Iz; imul Gv,EV,Iz; push Ib; imul Gv,EV,Ib; ins; outs */
        D_IZ, EV_GV | D_IZ, D_IB, EV_GV | D_IB, 0, 0, 0, 0,
        /* 70 jcc Jb */
        D_JB, D_JB, D_JB, D_JB, D_JB, D_JB, D_JB, D_JB,
        D_JB, D_JB, D_JB, D_JB, D_JB, D_JB, D_JB, D_JB,
        /* 80 group 1; test; xchg */
        EB | D_IB, EV | D_IZ, EB | D_IB, EV | D_IB, EB_GB, EV_GV, EB_GB, EV_GV,
        /* 88 mov; mov EV,Sw; lea; mov Sw,Ew; group 1a (pop EV) */
        EB_GB, EV_GV, EB_GB, EV_GV, EV_SW, GV_M, EV_SW, EV | D_GROUP,
        /* 90 nop, xchg reg,eax */
        ZV, ZV, ZV, ZV, ZV, ZV, ZV, ZV,
        /* 98 cwde; cdq; callf Ap; fwait; pushf; popf; sahf; lahf */
        0, 0, D_AP, 0, 0, 0, 0, 0,
        /* a0 mov al/eax,Ob/Ov and back; movs; cmps */
        D_MOFFS, D_MOFFS, D_MOFFS, D_MOFFS, 0, 0, 0, 0,
        /* a8 test al,Ib; test eax,Iz; stos; lods; scas */
        D_IB, D_IZ, 0, 0, 0, 0, 0, 0,
        /* b0 mov reg8,Ib */
        ZB | D_IB, ZB | D_IB, ZB | D_IB, ZB | D_IB, ZB | D_IB, ZB | D_IB, ZB | D_IB, ZB | D_IB,
        /* b8 mov reg,Iv */
        ZV | D_IZ, ZV | D_IZ, ZV | D_IZ, ZV | D_IZ, ZV | D_IZ, ZV | D_IZ, ZV | D_IZ, ZV | D_IZ,
        /* c0 group 2 by Ib; ret Iw; ret; les; lds; group 11 (mov EB,Ib; mov EV,Iz) */
        EB | D_IB, EV | D_IB, D_IW, 0, GV_M, GV_M, EB | D_IB | D_GROUP, EV | D_IZ | D_GROUP,
        /* c8 enter; leave; retf Iw; retf; int3; int Ib; into; iret */
        D_IWB, 0, D_IW, 0, 0, D_IB, 0, 0,
        /* d0 group 2 by 1 and by cl; aam; aad; salc; xlat */
        EB, EV, EB, EV, D_IB, D_IB, 0, 0,
        /* d8 x87 */
        ESC, ESC, ESC, ESC, ESC, ESC, ESC, ESC,
        /* e0 loopne; loope; loop; jecxz; in, out with an immediate port */
        D_JB, D_JB, D_JB, D_JB, D_IB, D_IB, D_IB, D_IB,
        /* e8 call Jz; jmp Jz; jmpf Ap; jmp Jb; in, out with port dx */
        D_JZ, D_JZ, D_AP, D_JB, 0, 0, 0, 0,
        /* f0 lock; int1; repne; rep; hlt; cmc; group 3 */
        0, 0, 0, 0, 0, 0, EB | D_GROUP, EV | D_GROUP,
        /* f8 clc; stc; cli; sti; cld; std; group 4; group 5 */
        0, 0, 0, 0, 0, 0, EB | D_GROUP, EV | D_GROUP,
};

/* the attributes of opcodes whose ModRM.reg is part of the opcode */
static uint16_t group_attrs( const struct cr86_insn *insn, unsigned int modrm, uint16_t attrs )
{
        unsigned int reg = X86_MODRM_REG( modrm );

        switch (insn->opcode)
        {
        case 0x8f:  /* pop EV; other values of reg are AMD's XOP prefix */
                if (reg) attrs |= D_INVALID;
                break;
        case 0xc6:  /* mov EB,Ib; c6 f8 is xabort Ib */
        case 0xc7:  /* mov EV,Iz; c7 f8 is xbegin Jz */
                if (modrm == 0xf8)
                {
                        attrs &= ~D_RM(3);
                        if (insn->opcode == 0xc7) attrs = (attrs & ~D_IMM_MASK) | D_JZ;
                }
                else if (reg) attrs |= D_INVALID;
                break;
        case 0xf6:  /* test EB,Ib; not; neg; mul; imul; div; idiv */
                if (reg < 2) attrs |= D_IB;
                break;
        case 0xf7:  /* test EV,Iz; not; neg; mul; imul; div; idiv */
                if (reg < 2) attrs |= D_IZ;
                break;
        case 0xfe:  /* inc EB; dec EB */
                if (reg > 1) attrs |= D_INVALID;
                break;
        case 0xff:  /* inc; dec; call; callf; jmp; jmpf; push */
                if (reg == 7) attrs |= D_INVALID;
                break;
        }
        return attrs;
}

/* status of an instruction that needs n more bytes from pos on */
static int need( unsigned int pos, unsigned int n, unsigned int avail )
{
        if (pos + n > X86_MAX_INSN_LEN) return CR86_DECODE_TOOLONG;
        if (pos + n > avail) return CR86_DECODE_SHORT;
        return CR86_DECODE_OK;
}

static uint32_t get_le( const uint8_t *p, unsigned int size )
{
        uint32_t val = 0;

        while (size--) val = (val << 8) | p[size];
        return val;
}

static int32_t sign_extend( uint32_t val, unsigned int size )
{
        unsigned int shift = 32 - 8 * size;

        return (int32_t)(val << shift) >> shift;
}

static int decode_prefix( struct cr86_insn *insn, uint8_t byte )
{
        switch (byte)
        {
        case X86_PFX_ES:
        case X86_PFX_CS:
        case X86_PFX_SS:
        case X86_PFX_DS:
        case X86_PFX_FS:
        case X86_PFX_GS:
                insn->seg = byte;
                return TRUE;
        case X86_PFX_OPSIZE:
                insn->opsize = TRUE;
                return TRUE;
        case X86_PFX_ADSIZE:
                insn->adsize = TRUE;
                return TRUE;
        case X86_PFX_LOCK:
                insn->lock = TRUE;
                return TRUE;
        case X86_PFX_REPNE:
        case X86_PFX_REP:
                insn->rep = byte;
                return TRUE;
        }
        return FALSE;
}

/* the SIB byte and displacement that follow a ModRM byte at pos - 1 */
static int decode_address( struct cr86_insn *insn, const uint8_t *code, unsigned int avail,
        unsigned int *pos )
{
        unsigned int size = 0;
        int status;

        if (insn->mod == 3) return CR86_DECODE_OK;

        if (insn->adsize)
        {
                /* 16-bit forms: no SIB, [disp16] for mod 0 with rm 6 */
                if (insn->mod == 1) size = 1;
                else if (insn->mod == 2 || insn->rm == 6) size = 2;
        }
        else
        {
                if (insn->rm == 4)
                {
                        if ((status = need( *pos, 1, avail ))) return status;
                        insn->sib_pos = *pos;
                        insn->scale = X86_SIB_SCALE( code[*pos] );
                        insn->index = X86_SIB_INDEX( code[*pos] );
                        insn->base = X86_SIB_BASE( code[*pos] );
                        (*pos)++;
                }
                if (insn->mod == 1) size = 1;
                else if (insn->mod == 2) size = 4;
                else if (insn->rm == 5 || (insn->sib_pos && insn->base == 5)) size = 4;
        }

        if (!size) return CR86_DECODE_OK;
        if ((status = need( *pos, size, avail ))) return status;
        insn->disp_pos = *pos;
        insn->disp_size = size;
        insn->disp = sign_extend( get_le( code + *pos, size ), size );
        *pos += size;
        return CR86_DECODE_OK;
}

static int decode_immediates( struct cr86_insn *insn, const uint8_t *code, unsigned int avail,
        unsigned int *pos, unsigned int type )
{
        unsigned int size, size2 = 0;
        int status;

        switch (type)
        {
        case D_IB:
        case D_JB:
                size = 1;
                break;
        case D_IW:
                size = 2;
                break;
        case D_IZ:
        case D_JZ:
                size = insn->opsize ? 2 : 4;
                break;
        case D_IWB:
                size = 2;
                size2 = 1;
                break;
        case D_AP:
                size = insn->opsize ? 2 : 4;
                size2 = 2;
                break;
        case D_MOFFS:
                size = insn->adsize ? 2 : 4;
                break;
        default:
                return CR86_DECODE_OK;
        }

        if ((status = need( *pos, size + size2, avail ))) return status;
        insn->imm_pos = *pos;
        insn->imm_size = size + size2;
        insn->imm = get_le( code + *pos, size );
        insn->imm2 = get_le( code + *pos + size, size2 );
        if (type == D_JB || type == D_JZ)
        {
                insn->imm = sign_extend( insn->imm, size );
                insn->rel = 1;
        }
        *pos += size + size2;
        return CR86_DECODE_OK;
}

/*
 * Decode the instruction at code (eip in the guest). avail bytes from code
 * on can be read. An instruction that would need bytes past the 15 the CPU
 * accepts is CR86_DECODE_TOOLONG even when they could be read; one that
 * needs bytes past avail before that is CR86_DECODE_SHORT.
 */
int cr86_decode( struct cr86_insn *insn, const uint8_t *code, unsigned int avail, uint32_t eip )
{
        unsigned int pos = 0;
        uint16_t attrs;
        int status;

        memset( insn, 0, sizeof(*insn) );
        insn->eip = eip;

        for (;;)
        {
                if ((status = need( pos, 1, avail ))) return status;
                if (!decode_prefix( insn, code[pos] )) break;
                pos++;
        }
        insn->prefixes = pos;

        insn->map = CR86_MAP_1BYTE;
        insn->opcode_pos = pos;
        insn->opcode = code[pos++];
        attrs = map_1byte[insn->opcode];
        /* the two-byte opcode map isn't decoded yet */
        if (insn->opcode == X86_ESC_0F) attrs = D_INVALID;

        if (attrs & D_MODRM)
        {
                if ((status = need( pos, 1, avail ))) return status;
                insn->modrm_pos = pos;
                insn->mod = X86_MODRM_MOD( code[pos] );
                insn->reg = X86_MODRM_REG( code[pos] );
                insn->rm = X86_MODRM_RM( code[pos] );
                if (attrs & D_GROUP) attrs = group_attrs( insn, code[pos], attrs );
                pos++;
                if ((status = decode_address( insn, code, avail, &pos ))) return status;
        }

        if ((status = decode_immediates( insn, code, avail, &pos, attrs & D_IMM_MASK ))) return status;

        insn->len = pos;
        memcpy( insn->bytes, code, pos );
        insn->reg_opnd = D_GET_REG( attrs );
        insn->rm_opnd = D_GET_RM( attrs );
        insn->opreg_opnd = D_GET_OPREG( attrs );
        insn->invalid = !!(attrs & D_INVALID);
        return CR86_DECODE_OK;
}
