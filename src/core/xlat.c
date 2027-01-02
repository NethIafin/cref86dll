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
 *
 * esp in guest -> R12d in host (handled via REX prefix)
 * jump target in guest -> R10d in host
 * R11d is scratch
 *
 * indirect instructions go via IBL (see ibl_table)
 */

#include "cache.h"
#include "cpu.h"
#include "decode.h"
#include "emit.h"
#include "xlat.h"
#include "os.h"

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
static uintptr_t gate_direct, gate_indirect, gate_unsupported;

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

/*
 * Indirect branch lookup (IBL): direct-mapped table on the low bits of
 * the guest target, per-block check stubs, dispatcher populates on miss.
 *
 * Design follows DynamoRIO's IBL (emit_inline_ibl_stub, fragment_entry_t).
 * Independent reimplementation; naming borrowed; see project README.
 */

/*
 * indirect branches - table of IBL_SIZE host addr indexed by the low bits of
 * the guest target. Slot holds the check entry of a block to confirm
 * that the target is its eip or gate_indirect.
 *
 * ibl_lookup jumps through the table with target in r10d
 * we are using jrcxz8 to not modify any flags
 */
#define IBL_SIZE        0x10000
static uintptr_t *ibl_table;
static uintptr_t ibl_lookup;

static uintptr_t emit_ibl_lookup( void )
{
        struct cr86_mem slot = { X86_R8, X86_R11, 8, 0, 0 };
        struct cr86_emit e;
        uint8_t *p = cr86_cache_reserve( 32 );

        if (!p) return 0;
        cr86_emit_init( &e, p, 32, cr86_cache_rx_delta() );
        cr86_emit_op_reg( &e, CR86_SIZE_32, X86_OP_MOVZX_GV_EW, X86_R11, X86_R10 );
        cr86_emit_op_plusr( &e, CR86_SIZE_64, X86_OP_MOV_R_IV, X86_R8 );
        cr86_emit_imm( &e, (uintptr_t)ibl_table, 8 );
        cr86_emit_op_mem( &e, CR86_SIZE_32, X86_OP_GRP5, CR86_OPEXT(X86_RM_GRP5_JMP), &slot );
        cr86_cache_commit( e.p );
        return (uintptr_t)p + cr86_cache_rx_delta();
}

/* the target of the block's indirect branches can now go straight to it */
void cr86_ibl_add( const struct cr86_block *block )
{
        __atomic_store_n( &ibl_table[block->eip % IBL_SIZE], block->ibl_code, __ATOMIC_RELEASE );
}

/* side effect - gate_direct and gate_unsupported are updated with references
 * to the respective gate type. We init it once for the process and then use
 * the gate_direct and gate_unsupported if we were successful
 * exit_indirect is for the syscalls and jumps that can't be patched
 * ibl table is for IBL jumps
 */
int cr86_xlat_init( uintptr_t exit_direct, uintptr_t exit_indirect, uintptr_t exit_unsupported )
{
        unsigned int i;

        gate_direct = emit_gate( exit_direct );
        gate_indirect = emit_gate( exit_indirect );
        gate_unsupported = emit_gate( exit_unsupported );
        if (cr86_block_init()) return -1;
        if (!(ibl_table = cr86_os_alloc( IBL_SIZE * sizeof(*ibl_table) ))) return -1;
        for (i = 0; i < IBL_SIZE; i++) ibl_table[i] = gate_indirect;
        ibl_lookup = emit_ibl_lookup();
        return gate_direct && gate_indirect && gate_unsupported && ibl_lookup ? 0 : -1;
}

/*
 * The check entry of a block for eip without modifying flags
 *
 * movq    %rcx, %r11
 * leal    -eip(%r10d), %ecx
 * jrcxz   hit
 * movq    %r11, %rcx
 * jmp     gate_indirect
 * hit:
 * movq    %r11, %rcx
 */
static void emit_ibl_check( struct cr86_emit *e, uint32_t eip )
{
        struct cr86_mem diff = { X86_R10, X86_NOREG, 1, (int32_t)-eip, 1 };
        uint8_t *hit;

        cr86_emit_op_reg( e, CR86_SIZE_64, X86_OP_MOV_GV_EV, X86_R11, X86_RCX );
        cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_LEA, X86_RCX, &diff );
        hit = cr86_emit_jrcxz8( e );
        cr86_emit_op_reg( e, CR86_SIZE_64, X86_OP_MOV_GV_EV, X86_RCX, X86_R11 );
        cr86_emit_jmp32( e, gate_indirect );
        cr86_emit_fix8( e, hit );
        cr86_emit_op_reg( e, CR86_SIZE_64, X86_OP_MOV_GV_EV, X86_RCX, X86_R11 );
}

/*
 * Design follows QEMU TCG's translation-block chaining (tb_add_jump /
 * tb_set_jmp_target). Independent reimplementation; see the Design
 * acknowledgments section in the project README.
 *
 * This acknowledgement is applied to emit_direct_exit and cr86_link
 */

/*
 * A direct exit to the guest's target:
 *       nop                                            (alignment)
 * site: jmp            slow                            (rel32 = 0, rewritten later)
 * slow: movl           target, %r10d
 *       leaq           site(%rip), %r11
 *       jmp            gate_direct
 */
static void emit_direct_exit( struct cr86_emit *e, uint32_t target )
{
        uintptr_t site;

        /* alignment nops until it is 4 byte aligned minus one */
        while ((cr86_emit_rx( e ) + 1) & 3) cr86_emit_byte( e, X86_OP_NOP );
        site = cr86_emit_rx( e );
        /* the rel of jump is aligned */
        cr86_emit_jmp32( e, site + 5 );

        cr86_emit_op_plusr( e, CR86_SIZE_32, X86_OP_MOV_R_IV, X86_R10 );
        cr86_emit_imm( e, target, 4 );

        cr86_emit_byte( e, X86_REX | X86_REX_W | X86_REX_R );
        cr86_emit_byte( e, X86_OP_LEA );
        cr86_emit_byte( e, X86_MODRM( 0, X86_R11, 5 ) );
        cr86_emit_imm( e, (uint32_t)(site - (cr86_emit_rx( e ) + 4)), 4 );

        cr86_emit_jmp32( e, gate_direct );
}

/* update jmp rel32 to the linked block */
void cr86_link( uintptr_t site, const struct cr86_block *to )
{
        uint8_t *rel = (uint8_t *)(site + 1 - cr86_cache_rx_delta());

        /* we can do atomic store because jmp rel32 part is aligned (see above) */
        __atomic_store_n( (int32_t *)rel, (int32_t)(to->code - (site + 5)), __ATOMIC_RELEASE );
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

/* mod == 0b11 means both reg and r/m are registers only */
static int has_memory_operand( const struct cr86_insn *insn )
{
        return insn->modrm_pos && insn->mod != 3;
}

/* either explicit use via modrm or implicit due to how instruction works */
static int uses_memory( const struct cr86_insn *insn )
{
        /* modrm.mod explicitly tells us it's a memory instruction */
        if (has_memory_operand( insn )) return TRUE;
        if (insn->map == CR86_MAP_1BYTE)
                /* no single instruction to cover all of them
                 * movb moffs8, %al
                 * movl moffs32, %eax
                 * movb %al, moffs8
                 * movl %eax, moffs32
                 * movsb (%esi), %es:(%edi)
                 * movsw/movsl
                 * cmpsb %es:(%edi), (%esi)
                 * cmpsw/cmpsl
                 * testb $imm8, %al
                 * testl $imm32, %eax
                 * stosb %al, %es:(%edi)
                 * stosw/stosl
                 * lodsb (%esi), %al
                 * lodsw/lodsl
                 * scasb %es:(%edi), %al
                 * scasw/scasl
                 */
                return (insn->opcode >= 0xa0 && insn->opcode <= 0xaf)
                /* xlatb */
                || insn->opcode == 0xd7;
                /* maskmovq %mm2, %mm1 / maskmovdqu %xmm2, %xmm1 */
        return insn->map == CR86_MAP_0F && insn->opcode == 0xf7;
}

/* needs easy stack translation */
static int uses_stack( const struct cr86_insn *insn )
{
        if (insn->map != CR86_MAP_1BYTE) return FALSE;
        switch (insn->opcode)
        {
        /* pushl $imm32; pushl $imm8; popl %r/m; ret $imm16; ret; call */
        case 0x60: case 0x61: case 0x68: case 0x6a: case 0x8f: case 0x9c: case 0x9d:
        case 0xc2: case 0xc3: case 0xc8: case 0xc9: case 0xe8:
                return TRUE;
        case 0xff:
                /* ModRM actually is instruction, not register
                 * call *r/m; jmp *r/m; pushl %r/m
                 */
                return insn->reg == 2 || insn->reg == 4 || insn->reg == 6;
        }
        /* pushl %r32; popl %r32 */
        return insn->opcode >= 0x50 && insn->opcode <= 0x5f;
}

/* adds REX prefix to turn ESP into R12. We can't use ESP, because stack is host's */
static unsigned int rex_for_esp( const struct cr86_insn *insn )
{
        unsigned int rex = 0;

        /* Reg field - extend via REX.R */
        if (insn->reg_opnd == CR86_OPND_GPR && insn->reg == CR86_ESP) rex |= X86_REX_R;

        /* ModRM.rm field - extend via REX.B */
        if (insn->modrm_pos && insn->mod == 3 && insn->rm_opnd == CR86_OPND_GPR && insn->rm == CR86_ESP)
                rex |= X86_REX_B;

        /* sib and ModRM.rm = memory (checked by has_memory_operand) is ESP-as-base - extend via REX.B */
        if (has_memory_operand( insn ) && insn->sib_pos && insn->base == CR86_ESP) rex |= X86_REX_B;

        /* register in opcode - extend via REX.B */
        if (insn->opreg_opnd == CR86_OPND_GPR && (insn->opcode & 7) == CR86_ESP) rex |= X86_REX_B;

        /* ESP can never be a SIB index, so REX.X will never be needed */
        return rex;
}

/* if instruction names ah, ch, dh or bh then REX will turn it into
 * spl, bpl, sil and dil */
static int names_high_byte( const struct cr86_insn *insn )
{
        if (insn->reg_opnd == CR86_OPND_GPR8 && insn->reg >= 4) return TRUE;
        if (insn->modrm_pos && insn->mod == 3 && insn->rm_opnd == CR86_OPND_GPR8 && insn->rm >= 4) return TRUE;
        if (insn->opreg_opnd == CR86_OPND_GPR8 && (insn->opcode & 7) >= 4) return TRUE;
        return FALSE;
}

static int is_segment_prefix( uint8_t byte )
{
        return byte == X86_PFX_ES || byte == X86_PFX_CS || byte == X86_PFX_SS || byte == X86_PFX_DS ||
               byte == X86_PFX_FS || byte == X86_PFX_GS;
}

static int is_moffs( const struct cr86_insn *insn )
{
        return insn->map == CR86_MAP_1BYTE && insn->opcode >= 0xa0 && insn->opcode <= 0xa3;
}

static int is_lea( const struct cr86_insn *insn )
{
        return insn->map == CR86_MAP_1BYTE && insn->opcode == X86_OP_LEA;
}

/* inc/dec hexes were converted to rex prefix */
static int is_inc_dec( const struct cr86_insn *insn )
{
        return insn->map == CR86_MAP_1BYTE && insn->opcode >= 0x40 && insn->opcode <= 0x4f;
}

/* mapping from guest to host */
static unsigned int host_reg( unsigned int reg )
{
        return reg == CR86_ESP ? X86_R12 : reg;
}

/* guest to host memory encoder */
static void guest_mem( struct cr86_emit *e, const struct cr86_insn *insn, struct cr86_mem *m,
        int32_t esp_delta)
{
        m->base = host_reg( insn->rm );
        m->index = X86_NOREG;
        m->scale = 1;
        m->disp = insn->disp;
        m->addr32 = 1;
        if (insn->sib_pos)
        {
                m->base = insn->mod == 0 && insn->base == 5 ? X86_NOREG : (int)host_reg( insn->base );
                m->index = insn->index == 4 ? X86_NOREG : (int)insn->index;
                m->scale = 1 << insn->scale;
        }
        else if (insn->mod == 0 && insn->rm == 5) m->base = X86_NOREG;
        if (m->base == X86_R12) m->disp += esp_delta;

        if (insn->seg != X86_PFX_FS || is_lea( insn )) return;
        if (m->base == X86_NOREG) m->base = X86_R14;
        else if (m->index == X86_NOREG)
        {
                m->index = X86_R14;
                m->scale = 1;
        }
        else
        {
                cr86_emit_op_mem( e, CR86_SIZE_32, 0x8d, X86_R11, m );
                m->base = X86_R14;
                m->index = X86_R11;
                m->scale = 1;
                m->disp = 0;
        }
}

/* convert easy instructions into host's mode
 * 1. drop segment prefixes - guest memory is flat
 * 2. 32 bit addr size and rex for exp
 * 3. [disp32] as SIB
 * 4. addr-size prefix makes moffs 32 bits again */
static void emit_copy( struct cr86_emit *e, const struct cr86_insn *insn )
{
        static const uint8_t moffs_to_modrm[4] = { 0x8a, 0x8b, 0x88, 0x89 };
        unsigned int i, rex, end, reg = insn->reg;
        int mem = has_memory_operand( insn );
        struct cr86_mem m;

        if (insn->reg_opnd == CR86_OPND_GPR) reg = host_reg( insn->reg );
        if (mem) guest_mem( e, insn, &m, 0 );

        /* emit all non-segment prefixes */
        for (i = 0; i < insn->prefixes; i++)
                if (!is_segment_prefix( insn->bytes[i] ))
                        cr86_emit_byte( e, insn->bytes[i] );

        /* force 32 bit addressing mode */
        if (uses_memory( insn )) cr86_emit_byte( e, X86_PFX_ADSIZE );

        if (is_moffs( insn ) && insn->seg == X86_PFX_FS)
        {
                struct cr86_mem fs = { X86_R14, X86_NOREG, 1, (int32_t)insn->imm, 1 };

                cr86_emit_byte( e, X86_REX | X86_REX_B );
                cr86_emit_byte( e, moffs_to_modrm[insn->opcode - 0xa0] );
                cr86_emit_modrm_mem( e, CR86_EAX, &fs );
                return;
        }

        rex = mem ? cr86_emit_mem_rex( reg, &m ) : rex_for_esp( insn );
        /* emit rex (fixes esp for now)
         * rex is always right before the instruction
         */
        if (rex) cr86_emit_byte( e, X86_REX | rex );

        /* opcode bytes up to modrm copied verbatim */
        end = insn->modrm_pos ? insn->modrm_pos : insn->opcode_pos + 1;

        for (i = insn->prefixes; i < end; i++) cr86_emit_byte( e, insn->bytes[i] );

        /* fix modrm into guest mem */
        if (mem) cr86_emit_modrm_mem( e, reg, &m );
        else if (insn->modrm_pos) cr86_emit_byte( e, insn->bytes[insn->modrm_pos] );

        /* re-emit rest of the isntruction */
        for (i = insn->imm_size ? insn->imm_pos : insn->len; i < insn->len; i++)
                cr86_emit_byte( e, insn->bytes[i] );
}

/* define stack slot located at guest's [esp + offset] */
static struct cr86_mem stack_slot( int32_t offset )
{
        struct cr86_mem m = { X86_R12, X86_NOREG, 1, offset, 1 };
        return m;
}

/* leal -delta(%r12), %r12d
 * we use lea because lea does not touch flags like zero/overflow/neg and so on
 */
static void emit_esp_add( struct cr86_emit *e, int32_t delta )
{
        struct cr86_mem m = stack_slot( delta );

        cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_LEA, X86_R12, &m );
}

/* push of a host register, or of imm when reg is X86_NOREG */
static void emit_push( struct cr86_emit *e, unsigned int size, int reg, uint32_t imm )
{
        struct cr86_mem m = stack_slot( -(int32_t)size );
        enum cr86_size sz = size == 2 ? CR86_SIZE_16 : CR86_SIZE_32;

        if (reg == X86_NOREG)
        {
                cr86_emit_op_mem( e, sz, X86_OP_MOV_EV_IZ, CR86_OPEXT(0), &m );
                cr86_emit_imm( e, imm, size );
        }
        else cr86_emit_op_mem( e, sz, X86_OP_MOV_EV_GV, reg, &m );

        /* easier to undo if we modify "esp" last */
        emit_esp_add( e, -(int32_t)size );
}

/* load target of the next jump/call/etc into r10d */
static void emit_load_target( struct cr86_emit *e, const struct cr86_insn *insn )
{
        struct cr86_mem m;

        if (insn->mod == 3)
        {
                cr86_emit_op_reg( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, X86_R10, host_reg( insn->rm ) );
                return;
        }
        guest_mem( e, insn, &m, 0 );
        cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, X86_R10, &m );
}

/* turn stack instructions into ones that use r12d
 * biggest reason for all this mess here is that we cannot use host's stack and we cannot jmp/call/ret
 * So we turn esp into r12d, stack instructions into leas and modification of r12d
 * returns/jumps/calls keep the guest destination in r10d that dispatcher later sees
 * I'll try to explain cases as much as I can
 */
static enum xlat_result translate_stack( struct cr86_emit *e, const struct cr86_insn *insn )
{
        unsigned int size = insn->opsize ? 2 : 4, reg = insn->opcode & 7;
        enum cr86_size sz = insn->opsize ? CR86_SIZE_16 : CR86_SIZE_32;
        uint32_t next = insn->eip + insn->len;
        struct cr86_mem m, top = stack_slot( 0 );

        UNSUPPORTED(insn->map != CR86_MAP_1BYTE || insn->invalid, XLAT_UNSUPPORTED)

        /* to be handled later */
        UNSUPPORTED(uses_memory( insn ) && insn->adsize, XLAT_UNSUPPORTED)

        switch (insn->opcode)
        {
        case 0x50: case 0x51: case 0x52: case 0x53:  /* push reg; push esp pushes the old esp */
        case 0x54: case 0x55: case 0x56: case 0x57:
                /* simplest one, emit push already does most of the job */
                emit_push( e, size, host_reg( reg ), 0 );
                return XLAT_NEXT;
        case 0x58: case 0x59: case 0x5a: case 0x5b:  /* pop reg */
        case 0x5c: case 0x5d: case 0x5e: case 0x5f:
                /* pop %esp: increment is discarded, esp IS the popped value */
                UNSUPPORTED(reg == CR86_ESP && insn->opcode >= 0x58 && insn->opcode <= 0x5f && insn->opsize, XLAT_UNSUPPORTED)
                /* value comes from old (%r12), esp adjusted after */
                cr86_emit_op_mem( e, sz, X86_OP_MOV_GV_EV, host_reg( reg ), &top );
                if (reg != CR86_ESP) emit_esp_add( e, size );
                return XLAT_NEXT;
        case 0x60:  /* pusha: eax, ecx, edx, ebx, the old esp, ebp, esi, edi */
                UNSUPPORTED(insn->opcode == 0x60 && insn->opsize, XLAT_UNSUPPORTED)
                /* move registers one by one into their slots in stack */
                for (reg = 0; reg < 8; reg++)
                {
                        m = stack_slot( -4 * (int32_t)(reg + 1) );
                        cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_MOV_EV_GV, host_reg( reg ), &m );
                }
                /* and then move esp by 8*4 */
                emit_esp_add( e, -32 );
                return XLAT_NEXT;
        case 0x61:  /* popa - fault comes before any change */
                UNSUPPORTED(insn->opcode == 0x61 && insn->opsize, XLAT_UNSUPPORTED)
                m = stack_slot( 28 );
                /* save into temporary */
                cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, X86_R10, &m );
                /* load them one by one, skipping ESP */
                for (reg = 7; reg > 0; reg--)
                {
                        if (reg == CR86_ESP) continue;
                        m = stack_slot( 4 * (7 - (int32_t)reg) );
                        cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, reg, &m );
                }
                cr86_emit_op_reg( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, CR86_EAX, X86_R10 );
                emit_esp_add( e, 32 );
                return XLAT_NEXT;
        case 0x68:  /* push Iz */
                /* also a simple one */
                emit_push( e, size, X86_NOREG, insn->imm );
                return XLAT_NEXT;
        case 0x6a:  /* push Ib */
                /* sign extended, needs a conversion */
                emit_push( e, size, X86_NOREG, (int8_t)insn->imm );
                return XLAT_NEXT;
        case 0x8f:  /* pop Ev */
                if (insn->reg) return XLAT_UNSUPPORTED;
                if (insn->mod == 3)
                {
                        /* pop %esp again, not doing it*/
                        UNSUPPORTED(insn->rm == CR86_ESP && insn->opcode == 0x8f, XLAT_UNSUPPORTED)
                        cr86_emit_op_mem( e, sz, X86_OP_MOV_GV_EV, host_reg( insn->rm ), &top );
                }
                else
                {
                        guest_mem( e, insn, &m, size );
                        cr86_emit_op_mem( e, sz, X86_OP_MOV_GV_EV, X86_R10, &top );
                        cr86_emit_op_mem( e, sz, X86_OP_MOV_EV_GV, X86_R10, &m );
                }
                emit_esp_add( e, size );
                return XLAT_NEXT;
        case 0x9c:  /* pushf: the guest's flags are the host's */
                cr86_emit_byte( e, X86_OP_PUSHF );
                cr86_emit_op_plusr( e, CR86_SIZE_32, X86_OP_POP_B, X86_R10 );
                emit_push( e, size, X86_R10, 0 );
                return XLAT_NEXT;
        case 0x9d:  /* popf; no single-stepping yet: TF stays clear */
                UNSUPPORTED(insn->opcode == 0x9d && insn->opsize, XLAT_UNSUPPORTED)
                cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, X86_R10, &top );
                emit_esp_add( e, 4 );
                cr86_emit_op_reg( e, CR86_SIZE_32, X86_OP_ALU_EV_IZ, X86_ALU_PLUSREG_AND, X86_R10 );
                /* remove singlestepping flag */
                cr86_emit_imm( e, ~0x100u, 4 );
                cr86_emit_op_plusr( e, CR86_SIZE_32, X86_OP_PUSH_B, X86_R10 );
                cr86_emit_byte( e, X86_OP_POPF );
                return XLAT_NEXT;
        case 0xc8:  /* enter Iw,0: push ebp, ebp = esp, esp -= Iw */
                UNSUPPORTED(insn->opcode == 0xc8 && (insn->opsize || insn->imm2), XLAT_UNSUPPORTED)
                emit_push( e, 4, CR86_EBP, 0 );
                cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_LEA, CR86_EBP, &top );
                emit_esp_add( e, -(int32_t)insn->imm );
                return XLAT_NEXT;
        case 0xc9:  /* leave: esp = ebp, pop ebp */
                UNSUPPORTED(insn->opcode == 0xc9 && insn->opsize, XLAT_UNSUPPORTED)
                m = (struct cr86_mem){ CR86_EBP, X86_NOREG, 1, 0, 1 };
                cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, X86_R10, &m );
                m.disp = 4;
                cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_LEA, X86_R12, &m );
                cr86_emit_op_reg( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, CR86_EBP, X86_R10 );
                return XLAT_NEXT;
        case 0xe8:  /* call Jz */
                UNSUPPORTED(insn->opsize && insn->opcode == 0xe8, XLAT_UNSUPPORTED)
                /* push return address and exit to target */
                emit_push( e, 4, X86_NOREG, next );
                emit_direct_exit( e, next + insn->imm );
                return XLAT_END;
        case 0xc2:  /* ret Iw */
        case 0xc3:  /* ret */
                UNSUPPORTED(insn->opsize && (insn->opcode == 0xc3 || insn->opcode == 0xc2), XLAT_UNSUPPORTED)
                /* target from guest stack into R10d and then go to displatcher */
                cr86_emit_op_mem( e, CR86_SIZE_32, X86_OP_MOV_GV_EV, X86_R10, &top );
                emit_esp_add( e, 4 + (insn->opcode == X86_OP_RET_IV ? insn->imm : 0) );
                cr86_emit_jmp32( e, ibl_lookup );
                return XLAT_END;
        case 0xff:
                switch (insn->reg)
                {
                case 2:  /* call Ev */
                        UNSUPPORTED(insn->opsize && insn->reg == 2, XLAT_UNSUPPORTED)
                        /* a memory address is computed before the push */
                        emit_load_target( e, insn );
                        emit_push( e, 4, X86_NOREG, next );
                        cr86_emit_jmp32( e, ibl_lookup );
                        return XLAT_END;
                case 4:  /* jmp Ev */
                        UNSUPPORTED(insn->adsize && insn->reg == 4, XLAT_UNSUPPORTED)
                        emit_load_target( e, insn );
                        cr86_emit_jmp32( e, ibl_lookup );
                        return XLAT_END;
                case 6:  /* push Ev */
                        if (insn->mod == 3)
                        {
                                emit_push( e, size, host_reg( insn->rm ), 0 );
                                return XLAT_NEXT;
                        }
                        guest_mem( e, insn, &m, 0 );
                        cr86_emit_op_mem( e, sz, X86_OP_MOV_GV_EV, X86_R10, &m );
                        emit_push( e, size, X86_R10, 0 );
                        return XLAT_NEXT;
                }
                break;
        }
        return XLAT_UNSUPPORTED;
}

/* inc/dec hexes became REX, inc/dec instructions are now 0xff /0 and /1
 * this operation is always successful
 */
static void translate_inc_dec( struct cr86_emit *e, const struct cr86_insn *insn )
{
        cr86_emit_op_reg( e, insn->opsize ? CR86_SIZE_16 : CR86_SIZE_32, X86_OP_GRP5,
                CR86_OPEXT( insn->opcode >> 3 & 1 ), host_reg( insn->opcode & 7 ) );
}

/* thankfully there are some instructions that run without any changes
 * so we want to handle them first. This also helpfully lists instructions
 * we need to convert
 */
static int runs_unchanged( const struct cr86_insn *insn )
{
        if (insn->invalid || insn->vex) return FALSE; /* can't translate what doesn't work. VEX needs always some special magic. */
        if (uses_memory( insn ))
        {
                UNSUPPORTED(insn->adsize, FALSE);
                UNSUPPORTED(insn->seg == X86_PFX_FS && !has_memory_operand( insn ) && !is_moffs( insn ), FALSE)
        }
        if (names_high_byte( insn ))
        {
                UNSUPPORTED(rex_for_esp( insn ) || (insn->seg == X86_PFX_FS && uses_memory( insn ) && !is_lea( insn )), FALSE)
        }

        if (insn->map == CR86_MAP_1BYTE)
        {
                switch (insn->opcode)
                {
                case 0x06: case 0x07: case 0x0e: case 0x16:  /* push and pop of segment registers */
                case 0x17: case 0x1e: case 0x1f:
                case 0x27: case 0x2f: case 0x37: case 0x3f:  /* daa, das, aaa, aas */
                case 0x60: case 0x61: case 0x62: case 0x63:  /* pusha, popa, bound, arpl */
                case 0x68: case 0x6a:                        /* push imm */
                case 0x6c: case 0x6d: case 0x6e: case 0x6f:  /* ins, outs */
                case 0x82:                                   /* group 1 alias: gone in 64-bit mode */
                case 0x8c: case 0x8e:                        /* mov from and to segment registers */
                case 0x8f:                                   /* pop Ev */
                case 0x9a: case 0x9c: case 0x9d:             /* callf; pushf; popf */
                case 0xc2: case 0xc3: case 0xca: case 0xcb:  /* ret, retf */
                case 0xc4: case 0xc5:                        /* les, lds: VEX in 64-bit mode */
                case 0xc8: case 0xc9:                        /* enter, leave */
                case 0xcc: case 0xcd: case 0xce: case 0xcf:  /* int3, int, into, iret */
                case 0xd4: case 0xd5: case 0xd6: case 0xd7:  /* aam, aad, salc, xlat */
                case 0xe0: case 0xe1: case 0xe2: case 0xe3:  /* loop*, jecxz */
                case 0xe8: case 0xea:                        /* call, jmpf */
                        UNSUPPORTED(insn->map == CR86_MAP_1BYTE, FALSE)
                case 0xc7:  /* xbegin */
                        UNSUPPORTED(insn->map == CR86_MAP_1BYTE && !(insn->reg != 7), FALSE)
                        return TRUE;
                case 0xff:  /* call, callf, jmp, jmpf, push */
                        UNSUPPORTED(insn->map == CR86_MAP_1BYTE && !(insn->reg < 2), FALSE)
                        return TRUE;
                }
                /* push, pop */
                UNSUPPORTED(!(insn->opcode < 0x50 || insn->opcode > 0x5f), FALSE)
                return TRUE;
        }
        if (insn->map == CR86_MAP_0F)
        {
                switch (insn->opcode)
                {
                case 0xa0: case 0xa1: case 0xa8: case 0xa9:  /* push and pop of fs and gs */
                case 0xb2: case 0xb4: case 0xb5:             /* lss, lfs, lgs */
                        UNSUPPORTED(insn->map == CR86_MAP_0F, FALSE)
                case 0x01:  /* sgdt and sidt store 10 bytes in 64-bit mode, 6 in 32 */
                        UNSUPPORTED(insn->map == CR86_MAP_0F && !(!has_memory_operand( insn ) || insn->reg > 1), FALSE)
                        return TRUE;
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

        if (insn->map == CR86_MAP_1BYTE && (insn->opcode == X86_OP_JMP_REL32 || insn->opcode == X86_OP_JMP_REL8))
        {
                emit_direct_exit( e, branch_target( insn ) );
                return XLAT_END;
        }
        if ((insn->map == CR86_MAP_1BYTE && insn->opcode >= X86_OP_JCC_REL8_B && insn->opcode <= X86_OP_JCC_REL8_T) ||
            (insn->map == CR86_MAP_0F && insn->opcode >= X86_OP_JCC_REL32_B && insn->opcode <= X86_OP_JCC_REL32_T))
        {
                /* invert condition to quickly skip with a short jcc rel8 */
                skip = cr86_emit_jcc8( e, (insn->opcode & 0xf) ^ 1 );

                /* either jump to target of the branch */
                emit_direct_exit( e, branch_target( insn ) );
                cr86_emit_fix8( e, skip );
                /* or jump to the next guest instruction */
                emit_direct_exit( e, next );
                /* either case, block is over */
                return XLAT_END;
        }

        if (is_inc_dec( insn ))
        {
                translate_inc_dec( e, insn );
                return XLAT_NEXT;
        }
        if (uses_stack( insn )) return translate_stack( e, insn );
        if (!runs_unchanged( insn )) return XLAT_UNSUPPORTED;

        emit_copy( e, insn );
        return XLAT_NEXT;
}

/* translate the guest code at eip into a new block, or NULL if the cache
 * or the memory for block records is used up */
struct cr86_block *cr86_translate( uint32_t eip )
{
        struct cr86_insn_map map[BLOCK_MAX_INSNS];
        struct cr86_block *block;
        struct cr86_insn insn;
        struct cr86_emit e;
        uintptr_t code, ibl_code;
        unsigned int i, count;
        uint32_t pc = eip;
        uint8_t *start;

        if (!(start = cr86_cache_reserve( BLOCK_MAX_SIZE ))) return NULL;
        cr86_emit_init( &e, start, BLOCK_MAX_SIZE, cr86_cache_rx_delta() );
        ibl_code = cr86_emit_rx( &e );
        emit_ibl_check( &e, eip );
        code = cr86_emit_rx( &e );

        for (count = 0; ; count++)
        {
                enum xlat_result res = XLAT_UNSUPPORTED;

                if (count == BLOCK_MAX_INSNS)
                {
                        emit_direct_exit( &e, pc );
                        break;
                }
                map[count].host = cr86_emit_rx( &e ) - code;
                map[count].guest = pc - eip;
                if (cr86_decode( &insn, (const uint8_t *)(uintptr_t)pc, X86_MAX_INSN_LEN, pc ) == CR86_DECODE_OK)
                        res = translate_insn( &e, &insn );
                if (res == XLAT_END)
                {
                        count++;
                        break;
                }
                if (res == XLAT_UNSUPPORTED)
                {
                        if (count) emit_direct_exit( &e, pc );
                        else emit_exit( &e, gate_unsupported, pc );
                        break;
                }
                pc += insn.len;
        }

        if (e.failed) return NULL;
        if (!(block = cr86_block_alloc( count ))) return NULL;
        block->eip = eip;
        block->code = code;
        block->ibl_code = ibl_code;
        block->code_end = cr86_emit_rx( &e );
        block->count = count;
        for (i = 0; i < count; i++) block->map[i] = map[i];
        cr86_cache_commit( e.p );
        cr86_block_add( block );
        return block;
}
