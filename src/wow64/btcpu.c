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

#include "nt.h"
#include "cache.h"

WINE_DEFAULT_DEBUG_CHANNEL(cref86cpu);

#define CODE_CACHE_SIZE (512 << 20)

BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, void *reserved )
{
        return TRUE;
}

void WINAPI BTCpuProcessInit( void )
{
        TRACE( "\n" );

        if (cr86_cache_init( CODE_CACHE_SIZE ))
        {
                ERR( "no code cache\n" );
                NtTerminateProcess( NtCurrentProcess(), STATUS_NO_MEMORY );
        }
}

void WINAPI BTCpuThreadInit( void )
{
        TRACE( "\n" );
}

void WINAPI BTCpuProcessTerm( HANDLE handle, BOOL after_terminate, NTSTATUS status )
{
        TRACE( "%p %d %lx\n", handle, after_terminate, status );
}

void WINAPI BTCpuThreadTerm( HANDLE thread, LONG exit_code )
{
        TRACE( "%p %ld\n", thread, exit_code );
}

void WINAPI BTCpuSimulate( void )
{
        I386_CONTEXT ctx;
        NTSTATUS status;

        ctx.ContextFlags = CONTEXT_I386_CONTROL;
        if (!(status = RtlWow64GetThreadContext( NtCurrentThread(), &ctx )))
        {
                FIXME( "can't run guest code yet, eip %08lx esp %08lx\n", ctx.Eip, ctx.Esp );
                status = STATUS_NOT_IMPLEMENTED;
        }
        else ERR( "can't get the guest context: %#lx\n", status );

        /* wow64 will re-call us if we return instead of terminating the process*/
        NtTerminateProcess( NtCurrentProcess(), status );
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
