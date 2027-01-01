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

#ifndef CR86_CORE_CPU_H
#define CR86_CORE_CPU_H

#include <stdint.h>
#include <stddef.h>

/* guest general registers
 * in the Intel order */
enum cr86_gpr
{
        CR86_EAX, CR86_ECX, CR86_EDX, CR86_EBX, CR86_ESP, CR86_EBP, CR86_ESI, CR86_EDI
};

/* why translated code left for the host (numbers, for the glue too) */
#define CR86_EXIT_ENTER         0       /* not left */
#define CR86_EXIT_DIRECT        1       /* a jump to the guest address in exit_arg. This jump type can be linked in future */
#define CR86_EXIT_UNSUPPORTED   2       /* an instruction at exit_arg that can't be translated */
#define CR86_EXIT_INDIRECT      3       /* a jump to the guest address in exit_arg */

/* each "cr86_cpu" is a state of the cpu in a guest thread */
struct cr86_cpu
{
        uint32_t gpr[8];        /* enum cr86_gpr */
        uint32_t eip;
        uint32_t eflags;
        uint64_t host_stack;    /* rsp while translated code runs */
        uint64_t next;          /* where translated code goes on */
        uint64_t exit_kind;     /* CR86_EXIT_* */
        uint64_t exit_arg;      /* r10 at the exit */
        uint64_t fs_base;       /* the guest's fsbase - TEB of the thread */
        uint64_t exit_site;     /* r11 at a direct exit */
        /* the guest's x87, SSE and AVX state while the host runs (xsave) */
        uint8_t xsave[] __attribute__((aligned(64)));
};

#define CR86_CPU_GPR            0x00
#define CR86_CPU_EIP            0x20
#define CR86_CPU_EFLAGS         0x24
#define CR86_CPU_HOST_STACK     0x28
#define CR86_CPU_NEXT           0x30
#define CR86_CPU_EXIT_KIND      0x38
#define CR86_CPU_EXIT_ARG       0x40
#define CR86_CPU_FS_BASE        0x48
#define CR86_CPU_EXIT_SITE      0x50
#define CR86_CPU_XSAVE          0x80

size_t cr86_cpu_size( void );
uintptr_t cr86_dispatch( struct cr86_cpu *cpu );

#endif /* CR86_CORE_CPU_H */
