/*
 * CREF86CPU BTCpu* implementation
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

#include "cache.h"
#include "cpu.h"
#include "glue.h"
#include "nt.h"
#include "os.h"
#include "xlat.h"
#include "x86.h"
#include <string.h>

WINE_DEFAULT_DEBUG_CHANNEL(cref86cpu);

#define CODE_CACHE_SIZE (512 << 20)

/* a thread's guest CPU is in this TLS slot of its 64-bit TEB; wow64 uses
 * slots 1, 3, 5, 7, 8 and 10, and ntdll keeps errno in 16
 * so slot 15 will work just fine here to park our reference to cr86_cpu */
#define CPU_TLS_SLOT    15

/* the calling thread's guest CPU
 * if it is not there, we make one and store it
 */
static struct cr86_cpu *get_cpu( void )
{
        struct cr86_cpu *cpu = NtCurrentTeb()->TlsSlots[CPU_TLS_SLOT];

        if (cpu) return cpu;
        if (!(cpu = cr86_os_alloc( cr86_cpu_size() )))
        {
                ERR( "no memory for the guest CPU\n" );
                NtTerminateProcess( NtCurrentProcess(), STATUS_NO_MEMORY );
        }
        cpu->fs_base = (ULONG_PTR)NtCurrentTeb() + NtCurrentTeb()->WowTebOffset;
        NtCurrentTeb()->TlsSlots[CPU_TLS_SLOT] = cpu;
        return cpu;
}

/* turn 32 bit context to our guest cpu structure */
static void context_to_cpu( const I386_CONTEXT *ctx, struct cr86_cpu *cpu )
{
        cpu->gpr[CR86_EAX] = ctx->Eax;
        cpu->gpr[CR86_ECX] = ctx->Ecx;
        cpu->gpr[CR86_EDX] = ctx->Edx;
        cpu->gpr[CR86_EBX] = ctx->Ebx;
        cpu->gpr[CR86_ESP] = ctx->Esp;
        cpu->gpr[CR86_EBP] = ctx->Ebp;
        cpu->gpr[CR86_ESI] = ctx->Esi;
        cpu->gpr[CR86_EDI] = ctx->Edi;
        cpu->eip = ctx->Eip;
        cpu->eflags = ctx->EFlags & ~0x100;  /* no single-stepping yet */
}

/* turns guest cpu into host context */
static void cpu_to_context( const struct cr86_cpu *cpu, I386_CONTEXT *ctx )
{
        ctx->Eax = cpu->gpr[CR86_EAX];
        ctx->Ecx = cpu->gpr[CR86_ECX];
        ctx->Edx = cpu->gpr[CR86_EDX];
        ctx->Ebx = cpu->gpr[CR86_EBX];
        ctx->Esp = cpu->gpr[CR86_ESP];
        ctx->Ebp = cpu->gpr[CR86_EBP];
        ctx->Esi = cpu->gpr[CR86_ESI];
        ctx->Edi = cpu->gpr[CR86_EDI];
        ctx->Eip = cpu->eip;
        ctx->EFlags = cpu->eflags;
}

/* the thread's CPU area - the 32-bit context, where wow64 and Wine expect
 * the guest state whenever they look at it */
static I386_CONTEXT *cpu_area( void )
{
        I386_CONTEXT *ctx;
        USHORT machine;
        NTSTATUS status;

        if ((status = RtlWow64GetCurrentCpuArea( &machine, (void **)&ctx, NULL )) ||
            machine != IMAGE_FILE_MACHINE_I386)
        {
                ERR( "no x86 CPU area: %#lx, machine %#x\n", status, machine );
                NtTerminateProcess( NtCurrentProcess(), status ? status : STATUS_NOT_IMPLEMENTED );
        }
        return ctx;
}

/* gates for syscalls
 * filled with INT3, and the gates themselves are UD2 so we never actually run what's there
 */
static UINT syscall_gate, unix_call_gate;

static void alloc_gates( void )
{
        MEM_ADDRESS_REQUIREMENTS below_2gb = { NULL, (void *)0x7fffffff, 0 };
        MEM_EXTENDED_PARAMETER param = { 0 };
        SIZE_T size = 0x1000;
        BYTE *page = NULL;

        param.Type = MemExtendedParameterAddressRequirements;
        param.Pointer = &below_2gb;
        if (NtAllocateVirtualMemoryEx( NtCurrentProcess(), (void **)&page, &size, MEM_RESERVE | MEM_COMMIT,
                        PAGE_READWRITE, &param, 1 ))
        {
                ERR( "no memory for the entry points\n" );
                NtTerminateProcess( NtCurrentProcess(), STATUS_NO_MEMORY );
        }
        memset( page, X86_OP_INT3, size );

        syscall_gate = (ULONG_PTR)page;
        page[0] = X86_ESC_0F;
        page[1] = X86_OP_UD2;

        unix_call_gate = syscall_gate + 16;
        page[16] = X86_ESC_0F;
        page[17] = X86_OP_UD2;
}

BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, void *reserved )
{
        return TRUE;
}

void WINAPI BTCpuProcessInit( void )
{
        TRACE( "\n" );

        alloc_gates();
        if (cr86_cache_init( CODE_CACHE_SIZE ) ||
            cr86_xlat_init( (uintptr_t)cr86_exit_direct, (uintptr_t)cr86_exit_indirect, (uintptr_t)cr86_exit_unsupported ))
        {
                ERR( "no code cache\n" );
                NtTerminateProcess( NtCurrentProcess(), STATUS_NO_MEMORY );
        }
}

void WINAPI BTCpuThreadInit( void )
{
        TRACE( "\n" );
        /* create new guest cpu for this thread
         * we will likely not use value returned by get_cpu here
         * but it gives us an oportunity to get it early enough */
        get_cpu();
}

void WINAPI BTCpuProcessTerm( HANDLE handle, BOOL after_terminate, NTSTATUS status )
{
        TRACE( "%p %d %lx\n", handle, after_terminate, status );
}

void WINAPI BTCpuThreadTerm( HANDLE thread, LONG exit_code )
{
        struct cr86_cpu *cpu = NtCurrentTeb()->TlsSlots[CPU_TLS_SLOT];

        TRACE( "%p %ld\n", thread, exit_code );

        /* only a thread that ends itself runs no more guest code */
        if (cpu && (!thread || thread == NtCurrentThread()))
        {
                NtCurrentTeb()->TlsSlots[CPU_TLS_SLOT] = NULL;
                cr86_os_free( cpu );
        }
}

void WINAPI BTCpuSimulate( void )
{
        struct cr86_cpu *cpu = get_cpu();
        context_to_cpu( cpu_area(), cpu );
        TRACE( "eip %08x esp %08x\n", cpu->eip, cpu->gpr[CR86_ESP] );
        cr86_run( cpu );
}

/*
 * call into wine. As in wow64cpu, the result goes into context's eax
 * A callback runs cr86_run again further down the stack, so the host
 * stack position is put back afterwards
 */
static void call_wine( struct cr86_cpu *cpu, void *fn, ULONGLONG a1, ULONGLONG a2, ULONGLONG a3 )
{
        WOW64_CPURESERVED *reserved = NtCurrentTeb()->TlsSlots[WOW64_TLS_CPURESERVED];
        ULONGLONG host_stack = cpu->host_stack;
        I386_CONTEXT *ctx = cpu_area();

        cpu_to_context( cpu, ctx );
        ctx->Eax = cr86_call_host( cpu, fn, a1, a2, a3 );
        cpu->host_stack = host_stack;
        reserved->Flags &= ~WOW64_CPURESERVED_FLAG_RESET_STATE;
        context_to_cpu( ctx, cpu );
}

/* the guest calls Wine through one of the entry points */
int cr86_os_target( struct cr86_cpu *cpu )
{
        const UINT *stack = (const UINT *)(ULONG_PTR)cpu->gpr[CR86_ESP];

        if (cpu->eip == syscall_gate)
        {
                /* called from a syscall thunk, with the syscall number in eax; the
                 * arguments follow its caller's return address */
                cpu->eip = stack[0];
                cpu->gpr[CR86_ESP] += 4;
                call_wine( cpu, Wow64SystemServiceEx, cpu->gpr[CR86_EAX], (ULONG_PTR)(stack + 2), 0 );
                return 1;
        }
        if (cpu->eip == unix_call_gate)
        {
                /* called with the handle, the code and the argument that are poped */
                cpu->eip = stack[0];
                cpu->gpr[CR86_ESP] += 20;
                call_wine( cpu, __wine_unix_call_dispatcher, *(const ULONGLONG *)(stack + 1), stack[3], stack[4] );
                return 1;
        }
        return 0;
}

void* WINAPI BTCpuGetBopCode( void )
{
        return (void *)(ULONG_PTR)syscall_gate;
}

void* WINAPI __wine_get_unix_opcode( void )
{
        return (void *)(ULONG_PTR)unix_call_gate;
}

NTSTATUS WINAPI BTCpuGetContext( HANDLE thread, HANDLE process, void *unknown,
        I386_CONTEXT *ctx )
{
        TRACE( "%p %p %p %p\n", thread, process, unknown, ctx );
        return RtlWow64GetThreadContext( thread, ctx );
}

NTSTATUS WINAPI BTCpuSetContext( HANDLE thread, HANDLE process, void *unknown,
        I386_CONTEXT *ctx )
{
        TRACE( "%p %p %p %p\n", thread, process, unknown, ctx );
        return RtlWow64SetThreadContext( thread, ctx );
}

/*
 * if an exception happened while running 64-bit code, wow64 will call this.
 * if it was in translated code, we need to move guest state into CPU area
 * and then move the exception into our run (cr86_run) frame as if it happened
 * there. The dispatcher then unwinds from there to wow64's cpu_simulate
 * and that in turn passes it to the guest.
 */
NTSTATUS WINAPI BTCpuResetToConsistentState( EXCEPTION_POINTERS *ptrs )
{
        CONTEXT *context = ptrs->ContextRecord;
        struct cr86_cpu *cpu = NtCurrentTeb()->TlsSlots[CPU_TLS_SLOT];
        struct machine_frame
        {
                ULONG64 rip;
                ULONG64 cs;
                ULONG64 eflags;
                ULONG64 rsp;
                ULONG64 ss;
        } *machine_frame;
        I386_CONTEXT *ctx;
        UINT eip;

        if (!cpu || !cr86_guest_eip( context->Rip, &eip )) return STATUS_SUCCESS;

        TRACE( "exception %#lx at %08x\n", ptrs->ExceptionRecord->ExceptionCode, eip );
        ctx = cpu_area();
        ctx->Eax = context->Rax;
        ctx->Ecx = context->Rcx;
        ctx->Edx = context->Rdx;
        ctx->Ebx = context->Rbx;
        ctx->Esp = context->R12;
        ctx->Ebp = context->Rbp;
        ctx->Esi = context->Rsi;
        ctx->Edi = context->Rdi;
        ctx->Eip = eip;
        ctx->EFlags = context->EFlags & ~(0x100 | 0x40000);
        if ((context->ContextFlags & CONTEXT_AMD64_FLOATING_POINT) == CONTEXT_AMD64_FLOATING_POINT)
        {
                /* the x87 and SSE state when the guest goes on
                 * the AVX upper halves stay as they were at the last exit */
                memcpy( cpu->xsave, &context->FltSave, sizeof(context->FltSave) );
                *(ULONG64 *)(cpu->xsave + 512) |= 3;
        }
        ptrs->ExceptionRecord->ExceptionAddress = (void *)(ULONG_PTR)eip;

        context->Rip = (ULONG_PTR)cr86_fault_unwind;
        context->Rsp = cpu->host_stack;
        /* the frame the 64-bit dispatcher's unwind information is referring to */
        machine_frame = (struct machine_frame *)(((ULONG_PTR)(ptrs->ExceptionRecord + 1) + 15) & ~15);
        machine_frame->rip = context->Rip;
        machine_frame->rsp = context->Rsp;
        return STATUS_SUCCESS;
}

BOOLEAN WINAPI BTCpuIsProcessorFeaturePresent( UINT feature )
{
        TRACE( "%u\n", feature );
        return RtlIsProcessorFeaturePresent( feature );
}

void WINAPI BTCpuNotifyMemoryFree( void *addr, SIZE_T size, ULONG type,
        BOOL is_post, NTSTATUS status )
{
        FIXME( "%p %#Ix %#lx %d %#lx: stub\n", addr, size, type, is_post, status );
}

void WINAPI BTCpuNotifyMemoryProtect( void *addr, SIZE_T size, ULONG prot,
        BOOL is_post, NTSTATUS status )
{
        /* FIXME( "%p %#Ix %#lx %d %#lx: stub\n", addr, size, prot, is_post, status ); */
}

void WINAPI BTCpuNotifyUnmapViewOfSection( void *addr, BOOL is_post, NTSTATUS status )
{
        FIXME( "%p %d %#lx: stub\n", addr, is_post, status );
}

void WINAPI BTCpuNotifyMemoryDirty( void *addr, SIZE_T size )
{
        FIXME( "%p %#Ix: stub\n", addr, size );
}

void WINAPI BTCpuFlushInstructionCache2( const void *addr, SIZE_T size )
{
        FIXME( "%p %#Ix: stub\n", addr, size );
}

void WINAPI BTCpuFlushInstructionCacheHeavy( const void *addr, SIZE_T size )
{
        FIXME( "%p %#Ix: stub\n", addr, size );
}
