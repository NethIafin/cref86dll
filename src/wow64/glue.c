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

        /* where an exception in translated code is moved to, with rsp at
         * cpu->host_stack, to leave through this frame; should never run */
        __ASM_GLOBL("cr86_fault_unwind") "\n\t"
        "ud2\n"
        /* exits from translated code; r10 holds their argument */
        /* this exit can be linked */
        __ASM_GLOBL("cr86_exit_direct") "\n\t"
        "movq $" STR(CR86_EXIT_DIRECT) "," CPU(EXIT_KIND) "\n\t"
        "jmp " __ASM_LOCAL_LABEL("save") "\n"
        /* this exit cannot be linked */
        __ASM_GLOBL("cr86_exit_indirect") "\n\t"
        "movq $" STR(CR86_EXIT_INDIRECT) "," CPU(EXIT_KIND) "\n\t"
        "jmp " __ASM_LOCAL_LABEL("save") "\n"
        /* this exit reports instruction and terminates the application */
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
        "movq %r11," CPU(EXIT_SITE) "\n\t"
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

/*
 * uint64_t cr86_call_host( struct cr86_cpu *cpu, void *fn, uint64_t a1,
 *                          uint64_t a2, uint64_t a3 )
 *
 * fn( a1, a2, a3 ) with the guest's x87/SSE/AVX state in the registers, as
 * on a CPU where 32- and 64-bit code share them: Wine takes a WoW64
 * thread's FP state from the registers in a system call. Afterwards the
 * state goes back into cpu, and the caller gets the calling convention's
 * FP environment and xmm6-15 back.
 */
__ASM_GLOBAL_FUNC( cr86_call_host,
        "pushq %rbx\n\t"
        __ASM_SEH(".seh_pushreg %rbx\n\t")
        "pushq %rsi\n\t"
        __ASM_SEH(".seh_pushreg %rsi\n\t")
        /* 0x20 of shadow space, a1 and a2 at 0x20 and 0x28, xmm6-15 at 0x30-0xc0 */
        "subq $0xd8,%rsp\n\t"
        __ASM_SEH(".seh_stackalloc 0xd8\n\t")
        "movdqa %xmm6,0x30(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm6,0x30\n\t")
        "movdqa %xmm7,0x40(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm7,0x40\n\t")
        "movdqa %xmm8,0x50(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm8,0x50\n\t")
        "movdqa %xmm9,0x60(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm9,0x60\n\t")
        "movdqa %xmm10,0x70(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm10,0x70\n\t")
        "movdqa %xmm11,0x80(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm11,0x80\n\t")
        "movdqa %xmm12,0x90(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm12,0x90\n\t")
        "movdqa %xmm13,0xa0(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm13,0xa0\n\t")
        "movdqa %xmm14,0xb0(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm14,0xb0\n\t")
        "movdqa %xmm15,0xc0(%rsp)\n\t"
        __ASM_SEH(".seh_savexmm %xmm15,0xc0\n\t")
        __ASM_SEH(".seh_endprologue\n\t")
        "movq %rcx,%rbx\n\t"
        "movq %rdx,%rsi\n\t"
        "movq %r8,0x20(%rsp)\n\t"
        "movq %r9,0x28(%rsp)\n\t"
        "movl $-1,%eax\n\t"
        "movl $-1,%edx\n\t"
        "xrstor " STR(CR86_CPU_XSAVE) "(%rbx)\n\t"
        "movq 0x20(%rsp),%rcx\n\t"
        "movq 0x28(%rsp),%rdx\n\t"
        "movq 0x110(%rsp),%r8\n\t"    /* a3, the fifth argument */
        "call *%rsi\n\t"
        "movq %rax,0x20(%rsp)\n\t"
        "movl $-1,%eax\n\t"
        "movl $-1,%edx\n\t"
        "xsave " STR(CR86_CPU_XSAVE) "(%rbx)\n\t"
        "fninit\n\t"
        "movl $0x1f80,0x28(%rsp)\n\t"
        "ldmxcsr 0x28(%rsp)\n\t"
        "movdqa 0x30(%rsp),%xmm6\n\t"
        "movdqa 0x40(%rsp),%xmm7\n\t"
        "movdqa 0x50(%rsp),%xmm8\n\t"
        "movdqa 0x60(%rsp),%xmm9\n\t"
        "movdqa 0x70(%rsp),%xmm10\n\t"
        "movdqa 0x80(%rsp),%xmm11\n\t"
        "movdqa 0x90(%rsp),%xmm12\n\t"
        "movdqa 0xa0(%rsp),%xmm13\n\t"
        "movdqa 0xb0(%rsp),%xmm14\n\t"
        "movdqa 0xc0(%rsp),%xmm15\n\t"
        "movq 0x20(%rsp),%rax\n\t"
        "addq $0xd8,%rsp\n\t"
        "popq %rsi\n\t"
        "popq %rbx\n\t"
        "ret" )
