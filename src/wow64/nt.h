/*
 * Minimal NT and WoW64 definitions used by cref86cpu
 *
 * Selected from Wine's include/minwindef.h, include/winnt.h,
 * include/basetsd.h, include/winternl.h and include/wine/debug.h
 * (wine-11.23) and reduced to what will be used by cref86cpu, December 2026
 *
 * Copyright 1996 Alexandre Julliard
 * Copyright 1999 Patrik Stridvall
 * Copyright (C) the Wine project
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
 * The CR86CPU_LOGPREFIX and LOG macros at the end of this file are not
 * covered by the license above. To the extent possible under law,
 * Andrii Yukhymchak has waived all copyright and related or neighboring
 * rights to them (CC0 1.0,
 * https://creativecommons.org/publicdomain/zero/1.0/).
 */

#ifndef CR86DLL_WOW64_NT_H
#define CR86DLL_WOW64_NT_H

#include <stddef.h>

/* x64 has one calling convention; the Windows ones are kept for the names */
#define WINAPI
#define NTAPI
#define NTSYSAPI	__attribute__((dllimport))

/* types (LLP64: long is 32 bits) */
typedef int			BOOL;
typedef unsigned char		BOOLEAN, BYTE;
typedef unsigned short		USHORT, WORD;
typedef unsigned int		UINT;
typedef long			LONG;
typedef unsigned long		ULONG, DWORD;
typedef long long		LONGLONG;
typedef unsigned long long	ULONGLONG, ULONG_PTR, UINT_PTR, SIZE_T;
typedef __WCHAR_TYPE__		WCHAR;
typedef void			*HANDLE, *HMODULE, *HINSTANCE;
typedef LONG			NTSTATUS;

#define TRUE	1
#define FALSE	0

/* the 32-bit guest's context (WOW64_CONTEXT) */
typedef struct _I386_CONTEXT {
	DWORD ContextFlags;
	DWORD Dr0, Dr1, Dr2, Dr3, Dr6, Dr7;
	BYTE FloatSave[112];
	DWORD SegGs, SegFs, SegEs, SegDs;
	DWORD Edi, Esi, Ebx, Edx, Ecx, Eax;
	DWORD Ebp, Eip, SegCs, EFlags, Esp, SegSs;
	BYTE ExtendedRegisters[512];
} I386_CONTEXT, WOW64_CONTEXT;

typedef struct _EXCEPTION_RECORD {
	DWORD ExceptionCode;
	DWORD ExceptionFlags;
	struct _EXCEPTION_RECORD *ExceptionRecord;
	void *ExceptionAddress;
	DWORD NumberParameters;
	ULONG_PTR ExceptionInformation[15];
} EXCEPTION_RECORD;

typedef struct _EXCEPTION_POINTERS {
	EXCEPTION_RECORD *ExceptionRecord;
	void *ContextRecord; /* CONTEXT * */
} EXCEPTION_POINTERS;

/* ntdll.dll imports */
NTSYSAPI NTSTATUS WINAPI RtlWow64GetThreadContext(HANDLE, I386_CONTEXT *);
NTSYSAPI NTSTATUS WINAPI RtlWow64SetThreadContext(HANDLE, const I386_CONTEXT *);
NTSYSAPI BOOLEAN WINAPI RtlIsProcessorFeaturePresent(UINT);

/* Wine debug */
NTSYSAPI int __wine_dbg_output(const char *);

/* Wrapper around wine debug */
#define CR86CPU_LOGPREFIX "cref86cpu:log:"
#define CR86CPU_WARNPREFIX "cref86cpu:warn:"
#define CR86CPU_ERRPREFIX "cref86cpu:err:"
#define LOG(x) __wine_dbg_output(CR86CPU_LOGPREFIX x)
#define WARN(x) __wine_dbg_output(CR86CPU_WARNPREFIX x)
#define ERR(x) __wine_dbg_output(CR86CPU_ERRPREFIX x)

#endif /* CR86DLL_WOW64_NT_H */
