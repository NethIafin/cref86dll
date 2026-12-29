/*
 * CREF86CPU block translator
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
 * Turns guest code into host code block by block.
 * Guest registers live in the host registers of the same number (esp aside).
 *
 * A block ends at a jump, call, being over BLOCK_MAX_INSNS
 */

#include "cache.h"
#include "cpu.h"
#include "decode.h"
#include "emit.h"
#include "xlat.h"

#define TRUE 1
#define FALSE 0

#define SUCCESS 0
#define FAIL (-1)

#define BLOCK_MAX_INSNS 128     /* at most this number of guest instructions */
#define BLOCK_MAX_SIZE  4096    /* host bytes, longest block */

enum xlat_result
{
        XLAT_NEXT,              /* translated, the block goes on */
        XLAT_END,               /* translated, the block ends after it */
        XLAT_UNSUPPORTED,       /* can't be translated */
};

/* gateways: absolute jumps at the start of the cache to the host's exits,
 * which may be out of the reach of a rel32 from translated code */
static uintptr_t gate_direct, gate_unsupported;

static uintptr_t emit_gate( uintptr_t target )
{
        struct cr86_emit e;
        uint8_t *p = cr86_cache_reserve( 16 );

        if (!p) return 0;
        /* amd64 has no jmp to 64 bit address
         * this is what we used in wine, works well here too.
         * We keep those as gates, so that we don't have to waste
         * 16 bytes on every issue we encounter. Emit a gate,
         * other instructions jump just a short rel to the gate
         * (just 5 bytes)
         */
        cr86_emit_init( &e, p, 16, cr86_cache_rx_delta() );
        /* jmp *0(%rip)*/
        cr86_emit_byte( &e, X86_OP_GRP5 );
        cr86_emit_byte( &e, X86_RM_JMP_RIP_RELATIVE );
        cr86_emit_imm( &e, 0, 4 );
        /* %rip -> jump to 0+target */
        cr86_emit_imm( &e, target, 8 );
        cr86_cache_commit( e.p );
        return (uintptr_t)p + cr86_cache_rx_delta();
}

/* side effect - gate_direct and gate_unsupported are updated with references
 * to the respective gate type. We init it once for the process and then use
 * the gate_direct and gate_unsupported if we were successful
 */
int cr86_xlat_init( uintptr_t exit_direct, uintptr_t exit_unsupported )
{
        gate_direct = emit_gate( exit_direct );
        gate_unsupported = emit_gate( exit_unsupported );
        return gate_direct && gate_unsupported ? SUCCESS : FAIL;
}

/* leave translated code for the host
 * store the target in guest-space into R10D
 * then jump to the gate
 */
static void emit_exit( struct cr86_emit *e, uintptr_t gate, uint32_t arg )
{
        cr86_emit_op_plusr( e, CR86_SIZE_32, X86_OP_MOV_RV_IV_B, X86_R10 );
        cr86_emit_imm( e, arg, 4 );
        cr86_emit_jmp32( e, gate );
}

/* we can't use esp in the guest space, as it belongs to the host
 * this checks instruction for esp
 */
static int names_esp( const struct cr86_insn *insn )
{
        if (insn->reg_opnd == CR86_OPND_GPR && insn->reg == CR86_ESP) return TRUE;
        if (insn->mod == 3 && insn->rm_opnd == CR86_OPND_GPR && insn->rm == CR86_ESP) return TRUE;
        if (insn->opreg_opnd == CR86_OPND_GPR && (insn->opcode & 7) == CR86_ESP) return TRUE;
        return FALSE;
}

/* thankfully there are some instructions that run without any changes
 * so we want to handle them first. This also helpfully lists instructions
 * we need to convert
 */
static int runs_unchanged( const struct cr86_insn *insn )
{
        if (insn->invalid || insn->vex) return FALSE; /* can't translate what doesn't work. VEX needs always some special magic. */
        if (insn->modrm_pos && insn->mod != 3) return FALSE;  /* a memory operand */
        if (names_esp( insn )) return FALSE; /* we need to change ESP into r12d */

        if (insn->map == CR86_MAP_1BYTE)
        {
                switch (insn->opcode)
                {
                case 0x06: case 0x07: case 0x0e: case 0x16:  /* push and pop of segment registers */
                case 0x17: case 0x1e: case 0x1f:
                case 0x27: case 0x2f: case 0x37: case 0x3f:  /* daa, das, aaa, aas */
                case 0x60: case 0x61: case 0x63:             /* pusha, popa, arpl */
                case 0x68: case 0x6a:                        /* push imm */
                case 0x6c: case 0x6d: case 0x6e: case 0x6f:  /* ins, outs */
                case 0x82:                                   /* group 1 alias: gone in 64-bit mode */
                case 0x8f:                                   /* pop Ev */
                case 0x9a: case 0x9c: case 0x9d:             /* callf; pushf; popf */
                case 0xa0: case 0xa1: case 0xa2: case 0xa3:  /* mov with moffs */
                case 0xa4: case 0xa5: case 0xa6: case 0xa7:  /* string instructions */
                case 0xaa: case 0xab: case 0xac: case 0xad:
                case 0xae: case 0xaf:
                case 0xc2: case 0xc3: case 0xca: case 0xcb:  /* ret, retf */
                case 0xc8: case 0xc9:                        /* enter, leave */
                case 0xcc: case 0xcd: case 0xce: case 0xcf:  /* int3, int, into, iret */
                case 0xd4: case 0xd5: case 0xd6: case 0xd7:  /* aam, aad, salc, xlat */
                case 0xe0: case 0xe1: case 0xe2: case 0xe3:  /* loop*, jecxz */
                case 0xe8: case 0xea:                        /* call, jmpf */
                        return FALSE;
                case 0xc7:  /* xbegin */
                        return insn->reg != 7;
                case 0xff:  /* call, callf, jmp, jmpf, push */
                        return insn->reg < 2;
                }
                /* inc, dec (REX prefixes in 64-bit mode); push, pop */
                return insn->opcode < 0x40 || insn->opcode > 0x5f;
        }
        if (insn->map == CR86_MAP_0F)
        {
                switch (insn->opcode)
                {
                case 0xa0: case 0xa1: case 0xa8: case 0xa9:  /* push and pop of fs and gs */
                case 0xf7:                                   /* maskmovq: stores through edi */
                        return FALSE;
                }
        }
        return TRUE;
}

static uint32_t branch_target( const struct cr86_insn *insn )
{
        uint32_t target = insn->eip + insn->len + insn->imm;

        /* a 16-bit operand size cuts eip to 16 bits */
        return insn->opsize ? target & 0xffff : target;
}

static enum xlat_result translate_insn( struct cr86_emit *e, const struct cr86_insn *insn )
{
        uint32_t next = insn->eip + insn->len;
        uint8_t *skip;
        unsigned int i;

        if (insn->map == CR86_MAP_1BYTE && (insn->opcode == X86_OP_JMP_REL32 || insn->opcode == X86_OP_JMP_REL8))
        {
                emit_exit( e, gate_direct, branch_target( insn ) );
                return XLAT_END;
        }
        if ((insn->map == CR86_MAP_1BYTE && insn->opcode >= X86_OP_JCC_REL8_B && insn->opcode <= X86_OP_JCC_REL8_T) ||
            (insn->map == CR86_MAP_0F && insn->opcode >= X86_OP_JCC_REL32_B && insn->opcode <= X86_OP_JCC_REL32_T))
        {
                /* invert condition to quickly skip with a short jcc rel8 */
                skip = cr86_emit_jcc8( e, (insn->opcode & 0xf) ^ 1 );

                /* either jump to target of the branch */
                emit_exit( e, gate_direct, branch_target( insn ) );
                cr86_emit_fix8( e, skip );
                /* or jump to the next guest instruction */
                emit_exit( e, gate_direct, next );
                /* either case, block is over */
                return XLAT_END;
        }
        if (!runs_unchanged( insn )) return XLAT_UNSUPPORTED;

        for (i = 0; i < insn->len; i++) cr86_emit_byte( e, insn->bytes[i] );
        return XLAT_NEXT;
}

/* translate the guest code at eip into a new block, or NULL if the cache
 * or the memory for block records is used up */
struct cr86_block *cr86_translate( uint32_t eip )
{
        struct cr86_block *block;
        struct cr86_insn insn;
        struct cr86_emit e;
        unsigned int count;
        uint32_t pc = eip;
        uint8_t *start;

        if (!(start = cr86_cache_reserve( BLOCK_MAX_SIZE ))) return NULL;
        if (!(block = cr86_block_alloc())) return NULL;
        cr86_emit_init( &e, start, BLOCK_MAX_SIZE, cr86_cache_rx_delta() );
        block->eip = eip;
        block->code = cr86_emit_rx( &e );

        for (count = 0; ; count++)
        {
                enum xlat_result res = XLAT_UNSUPPORTED;

                if (count == BLOCK_MAX_INSNS)
                {
                        emit_exit( &e, gate_direct, pc );
                        break;
                }
                if (cr86_decode( &insn, (const uint8_t *)(uintptr_t)pc, X86_MAX_INSN_LEN, pc ) == CR86_DECODE_OK)
                        res = translate_insn( &e, &insn );
                if (res == XLAT_END) break;
                if (res == XLAT_UNSUPPORTED)
                {
                        emit_exit( &e, count ? gate_direct : gate_unsupported, pc );
                        break;
                }
                pc += insn.len;
        }

        if (e.failed) return NULL;
        cr86_cache_commit( e.p );
        cr86_block_add( block );
        return block;
}
