/*
 * CREF86CPU dispatcher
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
 * assembly glue will be calling cr86_dispatch every time it needs to
 * leave from the code (jump/call/instruction that can't be translated)
 * then dispatcher finds an already translated block, or translates it
 */

#include "cpu.h"
#include "decode.h"
#include "os.h"
#include "xlat.h"

static void unsupported( struct cr86_cpu *cpu )
{
        struct cr86_insn insn;

        if (cr86_decode( &insn, (const uint8_t *)(uintptr_t)cpu->eip, X86_MAX_INSN_LEN, cpu->eip ))
                insn.len = 0;
        cr86_os_unsupported( cpu, insn.bytes, insn.len );
}

uintptr_t cr86_dispatch( struct cr86_cpu *cpu )
{
        struct cr86_block *block;

        switch (cpu->exit_kind)
        {
        case CR86_EXIT_ENTER:
                break;
        case CR86_EXIT_DIRECT:
       	case CR86_EXIT_INDIRECT:
                cpu->eip = cpu->exit_arg;
                break;
        default:
                cpu->eip = cpu->exit_arg;
                unsupported( cpu );
        }

        /* entries into the host */
        if (cr86_os_target( cpu ))
        {
                while (cr86_os_target( cpu ));
                cpu->exit_kind = CR86_EXIT_INDIRECT;
        }

        cr86_os_lock();
        if (!(block = cr86_block_lookup( cpu->eip )) && !(block = cr86_translate( cpu->eip )))
                cr86_os_fatal( "room for translated code" );
        if (cpu->exit_kind == CR86_EXIT_DIRECT) cr86_link( cpu->exit_site, block );
        else if (cpu->exit_kind == CR86_EXIT_INDIRECT) cr86_ibl_add( block );

        cr86_os_unlock();
        return block->code;
}
