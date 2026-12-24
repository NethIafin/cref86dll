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
#define D_GET_VVVV(a)   (((a) >> 16) & 3)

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
#define GV_EB   (D_MODRM | D_REG(CR86_OPND_GPR) | D_RM(CR86_OPND_GPR8))
#define GD_U    (D_MODRM | D_REG(CR86_OPND_GPR) | D_RM(CR86_OPND_OTHER))
#define V_EY    (D_MODRM | D_REG(CR86_OPND_OTHER) | D_RM(CR86_OPND_GPR))
#define V_W     (D_MODRM | D_REG(CR86_OPND_OTHER) | D_RM(CR86_OPND_OTHER))      /* vector registers */
#define UX      (D_MODRM | D_RM(CR86_OPND_OTHER))       /* ModRM.reg extends the opcode */
#define RD_CD   (EV_SW | D_MODREG)                      /* a control or debug register and a general one */
#define MEM     D_MODRM                                 /* a memory operand only */
#define UD      D_INVALID

#define TRUE 1
#define FALSE 0

static const uint32_t map_1byte[256] =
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

static const uint32_t map_0f[256] =
{
        /* 00 group 6; group 7; lar; lsl; -; syscall; clts; sysret */
        EV | D_GROUP, MEM | D_GROUP, EV_GV, EV_GV, UD, UD, 0, UD,
        /* 08 invd; wbinvd; -; ud2; -; prefetch; femms; 3DNow! (an Ib selects the operation) */
        0, 0, UD, 0, UD, MEM, UD, UD | UX | D_IB,
        /* 10 movups/movss ...; movhps ... */
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        /* 18 group 16 (prefetch); hint nops, MPX, endbr32, rdsspd; nop EV */
        MEM, EV, EV, EV, EV, EV, EV, EV,
        /* 20 mov from and to control and debug registers; mov to/from test registers (gone) */
        RD_CD, RD_CD, RD_CD, RD_CD,
        UD | MEM, UD | MEM, UD | MEM, UD | MEM,
        /* 28 movaps; cvtpi2ps/cvtsi2ss; movntps; cvttps2pi/cvttss2si; cvtps2pi/cvtss2si; ucomiss; comiss */
        V_W, V_W, V_W | D_PFX, V_W, V_W | D_PFX, V_W | D_PFX, V_W, V_W,
        /* 30 wrmsr; rdtsc; rdmsr; rdpmc; sysenter; sysexit; -; getsec */
        0, 0, 0, 0, UD, 0, UD, 0,
        /* 38 three-byte escape; -; three-byte escape; - */
        0, UD, 0, UD, UD, UD, UD, UD,
        /* 40 cmovcc */
        EV_GV, EV_GV, EV_GV, EV_GV, EV_GV, EV_GV, EV_GV, EV_GV,
        EV_GV, EV_GV, EV_GV, EV_GV, EV_GV, EV_GV, EV_GV, EV_GV,
        /* 50 movmskps; sqrtps ... maxps */
        GD_U, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        /* 60 punpcklbw ... movd Pd/Vd,Ey; movq/movdqa/movdqu */
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        V_W, V_W, V_W, V_W, V_W, V_W, V_EY, V_W,
        /* 70 pshufw/pshufd; groups 12-14 (shifts by Ib); pcmpeq; emms */
        V_W | D_IB, UX | D_IB, UX | D_IB, UX | D_IB, V_W, V_W, V_W, 0,
        /* 78 vmread/vmwrite and SSE4a's extrq/insertq; -; haddp; hsubp; movd Ey,Pd/Vd or movq; movq */
        UD | MEM, UD | MEM, UD, UD, V_W, V_W, V_EY | D_PFX, V_W,
        /* 80 jcc Jz */
        D_JZ, D_JZ, D_JZ, D_JZ, D_JZ, D_JZ, D_JZ, D_JZ,
        D_JZ, D_JZ, D_JZ, D_JZ, D_JZ, D_JZ, D_JZ, D_JZ,
        /* 90 setcc EB */
        EB, EB, EB, EB, EB, EB, EB, EB,
        EB, EB, EB, EB, EB, EB, EB, EB,
        /* a0 push fs; pop fs; cpuid; bt; shld Ib; shld cl; -; - */
        0, 0, 0, EV_GV, EV_GV | D_IB, EV_GV, UD, UD,
        /* a8 push gs; pop gs; rsm; bts; shrd Ib; shrd cl; group 15; imul Gv,EV */
        0, 0, 0, EV_GV, EV_GV | D_IB, EV_GV, EV | D_GROUP, EV_GV,
        /* b0 cmpxchg; lss; btr; lfs; lgs; movzx Gv,EB; movzx Gv,Ew */
        EB_GB, EV_GV, GV_M, EV_GV, GV_M, GV_M, GV_EB, EV_GV,
        /* b8 popcnt; ud1; group 8 (bt* Ib); btc; bsf/tzcnt; bsr/lzcnt; movsx Gv,EB; movsx Gv,Ew */
        EV_GV, EV_GV, EV | D_IB | D_GROUP, EV_GV, EV_GV, EV_GV, GV_EB, EV_GV,
        /* c0 xadd; cmpps; movnti; pinsrw; pextrw; shufps; group 9 */
        EB_GB, EV_GV, V_W | D_IB, GV_M, V_EY | D_IB, GD_U | D_IB, V_W | D_IB, EV | D_GROUP,
        /* c8 bswap reg */
        ZV, ZV, ZV, ZV, ZV, ZV, ZV, ZV,
        /* d0 addsubp; psrlw ... pmullw; movq/movq2dq/movdq2q; pmovmskb */
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, GD_U,
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        /* e0 pavgb ... cvtpd2dq; movntq ... */
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        /* f0 lddqu; psllw ... maskmovq; psubb ... paddd; ud0 Gv,EV */
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, V_W,
        V_W, V_W, V_W, V_W, V_W, V_W, V_W, EV_GV,
};

/* 0f 38: every opcode has ModRM and no immediate; most work on vector registers */
static uint32_t map_0f38_attrs( unsigned int opcode )
{
        switch (opcode)
        {
        case 0x80:  /* invept, invvpid, invpcid Gy,M */
        case 0x81:
        case 0x82:
        case 0xf5:  /* wrussd My,Gy */
        case 0xf9:  /* movdiri My,Gy */
                return GV_M;
        case 0xf0:  /* movbe Gy,My; crc32 Gd,Eb */
        case 0xf1:  /* movbe My,Gy; crc32 Gd,Ey */
                return GV_M | D_PFX;
        case 0xf6:  /* wrss; adcx; adox */
                return EV_GV;
        case 0xf2:  /* VEX only */
        case 0xf3:
        case 0xf4:
        case 0xf7:
                return UD | MEM;
        case 0xf8:  /* movdir64b, enqcmd, enqcmds: not run */
                return UD | MEM;
        }
        return V_W;
}

/* 0f 3a: every opcode has ModRM and an Ib */
static uint32_t map_0f3a_attrs( unsigned int opcode )
{
        switch (opcode)
        {
        case 0x14:  /* pextrb Rd/Mb,Vdq,Ib */
        case 0x15:  /* pextrw Rd/Mw,Vdq,Ib */
        case 0x16:  /* pextrd Ey,Vdq,Ib */
        case 0x17:  /* extractps Ed,Vdq,Ib */
        case 0x20:  /* pinsrb Vdq,Ry/Mb,Ib */
        case 0x22:  /* pinsrd Vdq,Ey,Ib */
                return V_EY | D_IB;
        }
        return V_W | D_IB;
}

/* the mandatory prefix of an SSE instruction: the last of f2/f3, else 66
 * also VEX's pp field */
static unsigned int mandatory_prefix( const struct cr86_insn *insn )
{
        if (insn->vex) return insn->vex_pp;
        if (insn->rep) return insn->rep;
        if (insn->opsize) return X86_PFX_OPSIZE;
        return 0;
}

/* the attributes of opcodes whose operands depend on the mandatory prefix */
static uint32_t prefix_attrs( const struct cr86_insn *insn, uint32_t attrs )
{
        unsigned int mp = mandatory_prefix( insn );
        int scalar = (mp == X86_PFX_REP || mp == X86_PFX_REPNE);

        attrs &= ~(D_REG(3) | D_RM(3));
        switch ((insn->map << 8) | insn->opcode)
        {
        case (CR86_MAP_0F << 8) | 0x2a:  /* cvtsi2ss/sd Vx,Ey; cvtpi2ps/pd Vx,Qpi */
                return attrs | D_REG(CR86_OPND_OTHER) | D_RM(scalar ? CR86_OPND_GPR : CR86_OPND_OTHER);
        case (CR86_MAP_0F << 8) | 0x2c:  /* cvttss2si/cvttsd2si Gy,Wx; cvttps2pi/pd2pi Ppi,Wx */
        case (CR86_MAP_0F << 8) | 0x2d:  /* cvtss2si/cvtsd2si Gy,Wx; cvtps2pi/pd2pi Ppi,Wx */
                return attrs | D_REG(scalar ? CR86_OPND_GPR : CR86_OPND_OTHER) | D_RM(CR86_OPND_OTHER);
        case (CR86_MAP_0F << 8) | 0x7e:  /* movd Ey,Pd/Vd; f3: movq Vq,Wq */
                if (mp == X86_PFX_REP) return attrs | D_REG(CR86_OPND_OTHER) | D_RM(CR86_OPND_OTHER);
                return attrs | D_REG(CR86_OPND_OTHER) | D_RM(CR86_OPND_GPR);
        case (CR86_MAP_0F38 << 8) | 0xf0:  /* f2: crc32 Gd,Eb */
                if (mp == X86_PFX_REPNE) return attrs | D_REG(CR86_OPND_GPR) | D_RM(CR86_OPND_GPR8);
                return attrs | D_REG(CR86_OPND_GPR);
        case (CR86_MAP_0F38 << 8) | 0xf1:  /* f2: crc32 Gd,Ey */
                if (mp == X86_PFX_REPNE) return attrs | D_REG(CR86_OPND_GPR) | D_RM(CR86_OPND_GPR);
                return attrs | D_REG(CR86_OPND_GPR);
        }
        return attrs;
}

/* the attributes of opcodes whose ModRM.reg is part of the opcode */
static uint32_t group_attrs_0f( const struct cr86_insn *insn, unsigned int modrm, uint32_t attrs )
{
        unsigned int mod = X86_MODRM_MOD( modrm ), reg = X86_MODRM_REG( modrm );

        switch (insn->opcode)
        {
        case 0x00:  /* sldt; str; lldt; ltr; verr; verw */
                if (reg > 5) attrs |= D_INVALID;
                break;
        case 0x01:  /* sgdt ...; register forms are fixed encodings, smsw and lmsw aside */
                if (mod == 3 && (reg == 4 || reg == 6)) attrs |= D_RM(CR86_OPND_GPR);
                if (modrm == 0xf8) attrs |= D_INVALID;  /* swapgs: 64-bit mode only */
                if (modrm >= 0xec && modrm <= 0xef && mandatory_prefix( insn ) == X86_PFX_REP)
                        attrs |= D_INVALID;  /* uiret, testui, clui, stui: 64-bit mode only */
                break;
        case 0xae:  /* fxsave ... clflush; fences; f3 with mod 3: rd/wr fs/gs base, ptwrite ... */
                if (mod == 3 && reg < 4 && mandatory_prefix( insn ) == X86_PFX_REP)
                        attrs |= D_INVALID;  /* rdfsbase ... wrgsbase: 64-bit mode only */
                break;
        case 0xba:  /* bt, bts, btr, btc Ev,Ib */
                if (reg < 4) attrs |= D_INVALID;
                break;
        case 0xc7:  /* cmpxchg8b ...; rdrand, rdseed, rdpid */
                if (mod == 3 && reg == 6 && mandatory_prefix( insn ) == X86_PFX_REP)
                        attrs |= D_INVALID;  /* senduipi: 64-bit mode only */
                break;
        }
        return attrs;
}

/* VEX encodings whose operands differ from the legacy ones of the opcode */
static uint32_t vex_attrs( const struct cr86_insn *insn, uint32_t attrs )
{
        switch ((insn->map << 8) | insn->opcode)
        {
        case (CR86_MAP_0F38 << 8) | 0xf2:  /* andn Gy,By,Ey */
        case (CR86_MAP_0F38 << 8) | 0xf5:  /* bzhi Gy,Ey,By; pdep, pext Gy,By,Ey */
        case (CR86_MAP_0F38 << 8) | 0xf6:  /* mulx By,Gy,rDX,Ey */
        case (CR86_MAP_0F38 << 8) | 0xf7:  /* bextr Gy,Ey,By; shlx, sarx, shrx */
                return EV_GV | D_VVVV(CR86_OPND_GPR);
        case (CR86_MAP_0F38 << 8) | 0xf3:  /* group 17: blsr, blsmsk, blsi By,Ey */
                return EV | D_VVVV(CR86_OPND_GPR);
        case (CR86_MAP_0F3A << 8) | 0xf0:  /* rorx Gy,Ey,Ib */
                return EV_GV | D_IB;
        }
        return attrs | D_VVVV(CR86_OPND_OTHER);
}

/* the attributes of opcodes whose ModRM.reg is part of the opcode */
static uint32_t group_attrs( const struct cr86_insn *insn, unsigned int modrm, uint32_t attrs )
{
        unsigned int reg = X86_MODRM_REG( modrm );

        if (insn->map == CR86_MAP_0F) return group_attrs_0f( insn, modrm, attrs );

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

/* a VEX prefix at *pos, or an EVEX one (invalid)
 * the map goes into insn->map */
static int decode_vex( struct cr86_insn *insn, const uint8_t *code, unsigned int avail,
        unsigned int *pos, int *invalid )
{
        static const uint8_t pp_prefix[4] = { 0, X86_PFX_OPSIZE, X86_PFX_REP, X86_PFX_REPNE };
        unsigned int p = *pos, mmmmm, wvvvvlpp;
        int status;

        switch (code[p])
        {
        case X86_VEX2:  /* R vvvv L pp */
                insn->vex = 2;
                mmmmm = 1;
                break;
        case X86_VEX3:  /* R X B mmmmm, W vvvv L pp */
                insn->vex = 3;
                mmmmm = code[p + 1] & 0x1f;
                break;
        default:  /* EVEX: P0 (R X B R' 0 mmm), P1 (W vvvv 1 pp), P2 */
                insn->vex = 4;
                mmmmm = code[p + 1] & 7;
                *invalid = 1;  /* AVX-512 isn't run - needs more testing */
                break;
        }
        if ((status = need( p, insn->vex + 1, avail ))) return status;

        wvvvvlpp = code[p + (insn->vex == 2 ? 1 : 2)];
        /* split it up so it is easier to work with later
         * this below is just binary separation logic
         */
        insn->vex_w = insn->vex == 2 ? 0 : wvvvvlpp >> 7;
        insn->vex_vvvv = (~wvvvvlpp >> 3) & 7;
        insn->vex_l = (wvvvvlpp >> 2) & 1;
        insn->vex_pp = pp_prefix[wvvvvlpp & 3];

        switch (mmmmm)
        {
        case 1: insn->map = CR86_MAP_0F; break;
        case 2: insn->map = CR86_MAP_0F38; break;
        case 3: insn->map = CR86_MAP_0F3A; break;
        default:
                insn->map = CR86_MAP_0F;
                *invalid = 1;
                break;
        }
        /* VEX after 66, f2, f3 or lock raises #UD */
        if (insn->opsize || insn->rep || insn->lock) *invalid = 1;
        *pos = p + insn->vex;
        return CR86_DECODE_OK;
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
        uint32_t attrs;
        int status, invalid = 0;

        memset( insn, 0, sizeof(*insn) );
        insn->eip = eip;

        /* keep decoding prefixes until done */
        for (;;)
        {
                if ((status = need( pos, 1, avail ))) return status;
                if (!decode_prefix( insn, code[pos] )) break;
                pos++;
        }
        insn->prefixes = pos;

        if (code[pos] == X86_VEX3 || code[pos] == X86_VEX2 || code[pos] == X86_EVEX)
        {
                if ((status = need( pos, 2, avail ))) return status;
                if (X86_MODRM_MOD( code[pos + 1] ) == 3 &&
                    (status = decode_vex( insn, code, avail, &pos, &invalid )))
                        return status;
        }
        /* extended opcodes w/o VEX
         * VEX is skipped because it already sets correct map
         */
        if (!insn->vex && code[pos] == X86_ESC_0F)
        {
                pos++;
                if ((status = need( pos, 1, avail ))) return status;
                /* extended-extended opcodes (fun!) */
                if (code[pos] == X86_ESC_0F38 || code[pos] == X86_ESC_0F3A)
                {
                        insn->map = code[pos] == X86_ESC_0F38 ? CR86_MAP_0F38 : CR86_MAP_0F3A;
                        pos++;
                        if ((status = need( pos, 1, avail ))) return status;
                }
                else insn->map = CR86_MAP_0F;
        }
        else if (!insn->vex)
        {
                insn->map = CR86_MAP_1BYTE;
        }

        insn->opcode_pos = pos;
        insn->opcode = code[pos++];

        /* different kinds of opcode sizes */
        switch (insn->map)
        {
        case CR86_MAP_1BYTE: attrs = map_1byte[insn->opcode]; break;
        case CR86_MAP_0F:    attrs = map_0f[insn->opcode]; break;
        case CR86_MAP_0F38:  attrs = map_0f38_attrs( insn->opcode ); break;
        /* I might have issues if I default to 0f3a, but it's fine */
        default:             attrs = map_0f3a_attrs( insn->opcode ); break;
        }
        if (insn->vex) attrs = vex_attrs( insn, attrs );
        if (attrs & D_PFX) attrs = prefix_attrs( insn, attrs );

        if (attrs & D_MODRM)
        {
                if ((status = need( pos, 1, avail ))) return status;
                insn->modrm_pos = pos;
                insn->mod = (attrs & D_MODREG) ? 3 : X86_MODRM_MOD( code[pos] );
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
        insn->vvvv_opnd = D_GET_VVVV( attrs );
        insn->invalid = invalid || (attrs & D_INVALID);
        return CR86_DECODE_OK;
}
