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

BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, void *reserved )
{
        return TRUE;
}

void WINAPI BTCpuProcessInit( void )
{
        TRACE( "\n" );

        if (cr86_cache_init( CODE_CACHE_SIZE ) ||
            cr86_xlat_init( (uintptr_t)cr86_exit_direct, (uintptr_t)cr86_exit_unsupported ))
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
        I386_CONTEXT *ctx;
        USHORT machine;
        NTSTATUS status;

        if ((status = RtlWow64GetCurrentCpuArea( &machine, (void **)&ctx, NULL )) ||
            machine != IMAGE_FILE_MACHINE_I386)
        {
                ERR( "no x86 CPU area: %#lx, machine %#x\n", status, machine );
                NtTerminateProcess( NtCurrentProcess(), status ? status : STATUS_NOT_IMPLEMENTED );
        }

        context_to_cpu( ctx, cpu );
        TRACE( "eip %08x esp %08x\n", cpu->eip, cpu->gpr[CR86_ESP] );
        cr86_run( cpu );
}

void* WINAPI BTCpuGetBopCode( void )
{
        FIXME( "stub\n" );
        return NULL;
}

void* WINAPI __wine_get_unix_opcode( void )
{
        FIXME( "stub\n" );
        return NULL;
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

NTSTATUS WINAPI BTCpuResetToConsistentState( EXCEPTION_POINTERS *ptrs )
{
        FIXME( "%p: stub\n", ptrs );
        return 0;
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
        FIXME( "%p %#Ix %#lx %d %#lx: stub\n", addr, size, prot, is_post, status );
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
