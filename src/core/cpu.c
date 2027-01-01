/*
 * CREF86CPU guest CPU state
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

#include "cpu.h"

/* this is to ensure we never break asm glue code */
_Static_assert( offsetof(struct cr86_cpu, gpr) == CR86_CPU_GPR, "gpr" );
_Static_assert( offsetof(struct cr86_cpu, eip) == CR86_CPU_EIP, "eip" );
_Static_assert( offsetof(struct cr86_cpu, eflags) == CR86_CPU_EFLAGS, "eflags" );
_Static_assert( offsetof(struct cr86_cpu, host_stack) == CR86_CPU_HOST_STACK, "host_stack" );
_Static_assert( offsetof(struct cr86_cpu, next) == CR86_CPU_NEXT, "next" );
_Static_assert( offsetof(struct cr86_cpu, exit_kind) == CR86_CPU_EXIT_KIND, "exit_kind" );
_Static_assert( offsetof(struct cr86_cpu, exit_arg) == CR86_CPU_EXIT_ARG, "exit_arg" );
_Static_assert( offsetof(struct cr86_cpu, fs_base) == CR86_CPU_FS_BASE, "fs_base" );
_Static_assert( offsetof(struct cr86_cpu, exit_site) == CR86_CPU_EXIT_SITE, "exit_site" );
_Static_assert( offsetof(struct cr86_cpu, xsave) == CR86_CPU_XSAVE, "xsave" );

static void cpuid( unsigned int leaf, unsigned int sub, unsigned int regs[4] )
{
        __asm__( "cpuid" : "=a" (regs[0]), "=b" (regs[1]), "=c" (regs[2]), "=d" (regs[3])
                 : "a" (leaf), "c" (sub) );
}

size_t cr86_cpu_size( void )
{
        unsigned int regs[4];

        cpuid( 0xd, 0, regs );
        return sizeof(struct cr86_cpu) + regs[1];
}
