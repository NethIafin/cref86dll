/*
 * CREF86CPU entry to and exits from translated code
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
 * We have to use assembly here because we cannot trust compiler to not muck
 * our registers. From the guest perspective, all registers from 32 bit CPU
 * are their own (besides esp).
 * The flags have to be preserved, C compiler will screw this up
 * This method needs many entry points, C compiler gives us just 1
 * The stack is host stack
 * Anyways... fun
 *
 * r15 is CPU reference
 * r10 is next jump/transfer
 * r11 is scratch
 * r12 is esp
 * r14 is fsbase
 */

#include "nt.h"
#include "asm.h"
#include "cpu.h"

#define STR_(x) #x
#define STR(x) STR_(x)
#define CPU(field) STR(CR86_CPU_##field) "(%r15)"
#define GPR(n) STR(CR86_CPU_GPR + 4 * n) "(%r15)"

/* void cr86_run( struct cr86_cpu *cpu ) */
__ASM_GLOBAL_FUNC( cr86_run,
        "pushq %rbp\n\t"
        __ASM_SEH(".seh_pushreg %rbp\n\t")
        "pushq %rbx\n\t"
        __ASM_SEH(".seh_pushreg %rbx\n\t")
        "pushq %rsi\n\t"
        __ASM_SEH(".seh_pushreg %rsi\n\t")
        "pushq %rdi\n\t"
        __ASM_SEH(".seh_pushreg %rdi\n\t")
        "pushq %r12\n\t"
        __ASM_SEH(".seh_pushreg %r12\n\t")
        "pushq %r13\n\t"
        __ASM_SEH(".seh_pushreg %r13\n\t")
        "pushq %r14\n\t"
        __ASM_SEH(".seh_pushreg %r14\n\t")
        "pushq %r15\n\t"
        __ASM_SEH(".seh_pushreg %r15\n\t")
        "subq $0xc8,%rsp\n\t"
        __ASM_SEH(".seh_stackalloc 0xc8\n\t")
        "movdqa %xmm6,0x20(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm6,0x20\n\t")
        "movdqa %xmm7,0x30(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm7,0x30\n\t")
        "movdqa %xmm8,0x40(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm8,0x40\n\t")
        "movdqa %xmm9,0x50(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm9,0x50\n\t")
        "movdqa %xmm10,0x60(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm10,0x60\n\t")
        "movdqa %xmm11,0x70(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm11,0x70\n\t")
        "movdqa %xmm12,0x80(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm12,0x80\n\t")
        "movdqa %xmm13,0x90(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm13,0x90\n\t")
        "movdqa %xmm14,0xa0(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm14,0xa0\n\t")
        "movdqa %xmm15,0xb0(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm15,0xb0\n\t")
        __ASM_SEH(".seh_endprologue\n\t")
        "movq %rcx,%r15\n\t"
        "movq %rsp," CPU(HOST_STACK) "\n\t"
        "movq $" STR(CR86_EXIT_ENTER) "," CPU(EXIT_KIND) "\n\t"
        "jmp " __ASM_LOCAL_LABEL("save_fp") "\n"

        /* exits from translated code; r10 holds their argument */
        __ASM_GLOBL("cr86_exit_direct") "\n\t"
        "movq $" STR(CR86_EXIT_DIRECT) "," CPU(EXIT_KIND) "\n\t"
        "jmp " __ASM_LOCAL_LABEL("save") "\n"
        __ASM_GLOBL("cr86_exit_unsupported") "\n\t"
        "movq $" STR(CR86_EXIT_UNSUPPORTED) "," CPU(EXIT_KIND) "\n"

        __ASM_LOCAL_LABEL("save") ":\n\t"
        "movl %eax," GPR(0) "\n\t"
        "movl %ecx," GPR(1) "\n\t"
        "movl %edx," GPR(2) "\n\t"
        "movl %ebx," GPR(3) "\n\t"
        "movl %r12d," GPR(4) "\n\t"
        "movl %ebp," GPR(5) "\n\t"
        "movl %esi," GPR(6) "\n\t"
        "movl %edi," GPR(7) "\n\t"
        "movq %r10," CPU(EXIT_ARG) "\n\t"
        "pushfq\n\t"
        "popq %r10\n\t"
        "movl %r10d," CPU(EFLAGS) "\n"

        /* the guest's FP state into cpu */
        __ASM_LOCAL_LABEL("save_fp") ":\n\t"
        "movl $-1,%eax\n\t"
        "movl $-1,%edx\n\t"
        "xsave " CPU(XSAVE) "\n\t"
        "movq " CPU(HOST_STACK) ",%rsp\n\t"
        "pushq $0\n\t"
        "popfq\n\t"
        "movl $0x1f80,0x10(%rsp)\n\t"
        "ldmxcsr 0x10(%rsp)\n\t"
        "fninit\n\t"
        "movq %r15,%rcx\n\t"
        "call cr86_dispatch\n\t"

        /* back into translated code at the address from cr86_dispatch */
        "movq %rax," CPU(NEXT) "\n\t"
        "movl $-1,%eax\n\t"
        "movl $-1,%edx\n\t"
        "xrstor " CPU(XSAVE) "\n\t"
        "movq " CPU(FS_BASE) ",%r14\n\t"
        "movl " CPU(EFLAGS) ",%eax\n\t"
        "pushq %rax\n\t"
        "popfq\n\t"
        "movl " GPR(0) ",%eax\n\t"
        "movl " GPR(1) ",%ecx\n\t"
        "movl " GPR(2) ",%edx\n\t"
        "movl " GPR(3) ",%ebx\n\t"
        "movl " GPR(4) ",%r12d\n\t"
        "movl " GPR(5) ",%ebp\n\t"
        "movl " GPR(6) ",%esi\n\t"
        "movl " GPR(7) ",%edi\n\t"
        "jmp *" CPU(NEXT) )
