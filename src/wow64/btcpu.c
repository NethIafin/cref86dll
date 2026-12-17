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

BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, void *reserved )
{
	return TRUE;
}

void WINAPI BTCpuProcessInit( void )
{
	LOG( "BTCpuProcessInit\n" );
}

void WINAPI BTCpuThreadInit( void )
{
	LOG( "BTCpuThreadInit\n" );
}

void WINAPI BTCpuProcessTerm( HANDLE handle, BOOL after_terminate, NTSTATUS status )
{
	LOG( "BTCpuProcessTerm\n" );
}

void WINAPI BTCpuThreadTerm( HANDLE thread, LONG exit_code )
{
	LOG( "BTCpuThreadTerm\n" );
}

void WINAPI BTCpuSimulate( void )
{
	LOG( "BTCpuSimulate\n" );
}

void* WINAPI BTCpuGetBopCode( void )
{
	LOG( "BTCpuGetBopCode\n" );
	return NULL;
}

void* WINAPI __wine_get_unix_opcode( void )
{
	LOG( "__wine_get_unix_opcode\n" );
	return NULL;
}

NTSTATUS WINAPI BTCpuGetContext( HANDLE thread, HANDLE process, void *unknown,
	I386_CONTEXT *ctx )
{
	LOG( "BTCpuGetContext\n" );
	return RtlWow64GetThreadContext( thread, ctx );
}

NTSTATUS WINAPI BTCpuSetContext( HANDLE thread, HANDLE process, void *unknown,
	I386_CONTEXT *ctx )
{
	LOG( "BTCpuSetContext\n" );
	return RtlWow64SetThreadContext( thread, ctx );
}

NTSTATUS WINAPI BTCpuResetToConsistentState( EXCEPTION_POINTERS *ptrs )
{
	LOG( "BTCpuResetToConsistentState\n" );
	return 0;
}

BOOLEAN WINAPI BTCpuIsProcessorFeaturePresent( UINT feature )
{
	LOG( "BTCpuIsProcessorFeaturePresent\n" );
	return RtlIsProcessorFeaturePresent( feature );
}

void WINAPI BTCpuNotifyMemoryFree( void *addr, SIZE_T size, ULONG type,
	BOOL is_post, NTSTATUS status )
{
	LOG( "BTCpuNotifyMemoryFree\n" );
}

void WINAPI BTCpuNotifyMemoryProtect(void *addr, SIZE_T size, ULONG prot,
	BOOL is_post, NTSTATUS status)
{
	LOG("BTCpuNotifyMemoryProtect\n");
}

void WINAPI BTCpuNotifyUnmapViewOfSection( void *addr, BOOL is_post, NTSTATUS status )
{
	LOG( "BTCpuNotifyUnmapViewOfSection\n" );
}

void WINAPI BTCpuNotifyMemoryDirty( void *addr, SIZE_T size )
{
	LOG( "BTCpuNotifyMemoryDirty\n" );
}

void WINAPI BTCpuFlushInstructionCache2( const void *addr, SIZE_T size )
{
	LOG( "BTCpuFlushInstructionCache2\n" );
}

void WINAPI BTCpuFlushInstructionCacheHeavy( const void *addr, SIZE_T size )
{
	LOG( "BTCpuFlushInstructionCacheHeavy\n" );
}
