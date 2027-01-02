/*
 * Minimal NT and WoW64 definitions used by cref86cpu
 *
 * include/minwindef.h - Copyright 1996 Alexandre Julliard
 * include/winnt.h - Copyright 1996 Alexandre Julliard
 * include/basetsd.h - Copyright (C) 1999 Patrik Stridvall
 * include/winternl.h - Copyright (C) the Wine project
 * include/ntstatus.h - Copyright 1996 Alexandre Julliard
 * include/wine/debug.h - Copyright 1999 Patrik Stridvall
 * include/msvcrt/stdio.h - public domain
 * Wine OpenBSD Port (NethIafin/wine, branch openbsd-master) include/winnt.h
 *      NtCurrentTeb - Copyright (C) 2026 Andrii Yukhymchak
 *
 * This file is a modified, reduced derivative of the files named
 * above and is NOT a file from the Wine source tree. Modifications
 * made in December 2026 / January 2027 by Andrii Yukhymchak.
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

#ifndef CR86DLL_WOW64_NT_H
#define CR86DLL_WOW64_NT_H

#include <stdarg.h>
#include <stddef.h>

/* x64 has one calling convention; the Windows ones are kept for the names */
#define WINAPI
#define NTAPI
#define NTSYSAPI        __attribute__((dllimport))

/* types (LLP64: long is 32 bits) */
typedef int                     BOOL;
typedef unsigned char           BOOLEAN, BYTE;
typedef unsigned short          USHORT, WORD;
typedef unsigned int            UINT;
typedef long                    LONG;
typedef unsigned long           ULONG, DWORD;
typedef long long               LONGLONG;
typedef unsigned long long      ULONGLONG, ULONG64, ULONG_PTR, UINT_PTR, SIZE_T, DWORD64;
typedef __WCHAR_TYPE__          WCHAR;
typedef void                    *HANDLE, *HMODULE, *HINSTANCE;
typedef LONG                    NTSTATUS;
typedef DWORD                   ACCESS_MASK;

#define STATUS_SUCCESS                   ((NTSTATUS) 0x00000000)
#define STATUS_NOT_IMPLEMENTED           ((NTSTATUS) 0xC0000002)
#define STATUS_INVALID_PARAMETER         ((NTSTATUS) 0xC000000D)
#define STATUS_NO_MEMORY                 ((NTSTATUS) 0xC0000017)

typedef union _LARGE_INTEGER {
    struct {
        DWORD    LowPart;
        LONG     HighPart;
    } u;
    LONGLONG QuadPart;
} LARGE_INTEGER, *PLARGE_INTEGER;

#define TRUE    1
#define FALSE   0

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 202311L)
#define C_ASSERT(e) static_assert(e, #e)
#elif defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
#define C_ASSERT(e) _Static_assert(e, #e)
#else
#define C_ASSERT(e) extern void __C_ASSERT__(int [(e)?1:-1])
#endif

#define CONTEXT_i386      0x00010000
#define CONTEXT_I386_CONTROL   (CONTEXT_i386 | 0x0001) /* SS:SP, CS:IP, FLAGS, BP */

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

/* the x86-64 context (winnt.h) */
typedef struct __attribute__((aligned(16))) _M128A {
    ULONGLONG Low;
    LONGLONG High;
} M128A, *PM128A;

typedef struct __attribute__((aligned(16))) _XSAVE_FORMAT {
    WORD ControlWord;        /* 000 */
    WORD StatusWord;         /* 002 */
    BYTE TagWord;            /* 004 */
    BYTE Reserved1;          /* 005 */
    WORD ErrorOpcode;        /* 006 */
    DWORD ErrorOffset;       /* 008 */
    WORD ErrorSelector;      /* 00c */
    WORD Reserved2;          /* 00e */
    DWORD DataOffset;        /* 010 */
    WORD DataSelector;       /* 014 */
    WORD Reserved3;          /* 016 */
    DWORD MxCsr;             /* 018 */
    DWORD MxCsr_Mask;        /* 01c */
    M128A FloatRegisters[8]; /* 020 */
    M128A XmmRegisters[16];  /* 0a0 */
    BYTE Reserved4[96];      /* 1a0 */
} XSAVE_FORMAT, *PXSAVE_FORMAT;

typedef struct __attribute__((aligned(16))) _CONTEXT {
    DWORD64 P1Home;          /* 000 */
    DWORD64 P2Home;          /* 008 */
    DWORD64 P3Home;          /* 010 */
    DWORD64 P4Home;          /* 018 */
    DWORD64 P5Home;          /* 020 */
    DWORD64 P6Home;          /* 028 */

    /* Control flags */
    DWORD ContextFlags;      /* 030 */
    DWORD MxCsr;             /* 034 */

    /* Segment */
    WORD SegCs;              /* 038 */
    WORD SegDs;              /* 03a */
    WORD SegEs;              /* 03c */
    WORD SegFs;              /* 03e */
    WORD SegGs;              /* 040 */
    WORD SegSs;              /* 042 */
    DWORD EFlags;            /* 044 */

    /* Debug */
    DWORD64 Dr0;             /* 048 */
    DWORD64 Dr1;             /* 050 */
    DWORD64 Dr2;             /* 058 */
    DWORD64 Dr3;             /* 060 */
    DWORD64 Dr6;             /* 068 */
    DWORD64 Dr7;             /* 070 */

    /* Integer */
    DWORD64 Rax;             /* 078 */
    DWORD64 Rcx;             /* 080 */
    DWORD64 Rdx;             /* 088 */
    DWORD64 Rbx;             /* 090 */
    DWORD64 Rsp;             /* 098 */
    DWORD64 Rbp;             /* 0a0 */
    DWORD64 Rsi;             /* 0a8 */
    DWORD64 Rdi;             /* 0b0 */
    DWORD64 R8;              /* 0b8 */
    DWORD64 R9;              /* 0c0 */
    DWORD64 R10;             /* 0c8 */
    DWORD64 R11;             /* 0d0 */
    DWORD64 R12;             /* 0d8 */
    DWORD64 R13;             /* 0e0 */
    DWORD64 R14;             /* 0e8 */
    DWORD64 R15;             /* 0f0 */

    /* Counter */
    DWORD64 Rip;             /* 0f8 */

    /* Floating point */
    XSAVE_FORMAT FltSave;    /* 100 */

    /* Vector */
    M128A VectorRegister[26];     /* 300 */
    DWORD64 VectorControl;        /* 4a0 */

    /* Debug control */
    DWORD64 DebugControl;         /* 4a8 */
    DWORD64 LastBranchToRip;      /* 4b0 */
    DWORD64 LastBranchFromRip;    /* 4b8 */
    DWORD64 LastExceptionToRip;   /* 4c0 */
    DWORD64 LastExceptionFromRip; /* 4c8 */
} CONTEXT;

C_ASSERT( sizeof(CONTEXT) == 0x4d0 );

#define CONTEXT_AMD64   0x00100000
#define CONTEXT_AMD64_FLOATING_POINT (CONTEXT_AMD64 | 0x0008)

typedef struct _EXCEPTION_POINTERS {
        EXCEPTION_RECORD *ExceptionRecord;
        CONTEXT *ContextRecord;
} EXCEPTION_POINTERS;

/* memory and sections */
#define MEM_COMMIT               0x00001000
#define MEM_RESERVE              0x00002000
#define MEM_RELEASE               0x00008000
#define PAGE_READWRITE                  0x00000004
#define PAGE_EXECUTE_READ               0x00000020
#define PAGE_EXECUTE_READWRITE          0x00000040
#define SEC_COMMIT              0x08000000
#define SECTION_MAP_WRITE          0x0002
#define SECTION_MAP_READ           0x0004
#define SECTION_MAP_EXECUTE        0x0008

typedef struct _MEM_ADDRESS_REQUIREMENTS
{
  void      *LowestStartingAddress;
  void      *HighestEndingAddress;
  SIZE_T     Alignment;
} MEM_ADDRESS_REQUIREMENTS, *PMEM_ADDRESS_REQUIREMENTS;

#define MEM_EXTENDED_PARAMETER_TYPE_BITS 8

typedef enum MEM_EXTENDED_PARAMETER_TYPE {
    MemExtendedParameterInvalidType = 0,
    MemExtendedParameterAddressRequirements,
} MEM_EXTENDED_PARAMETER_TYPE;

typedef struct __attribute__((aligned(8))) MEM_EXTENDED_PARAMETER {
    struct
    {
        DWORD64 Type : MEM_EXTENDED_PARAMETER_TYPE_BITS;
        DWORD64 Reserved : 64 - MEM_EXTENDED_PARAMETER_TYPE_BITS;
    };

    union
    {
        DWORD64 ULong64;
        void *Pointer;
        SIZE_T Size;
        HANDLE Handle;
        DWORD ULong;
    };
} MEM_EXTENDED_PARAMETER, *PMEM_EXTENDED_PARAMETER;

/* WoW64: the CPU area of a thread, then its 32-bit context */
typedef struct _WOW64_CPURESERVED
{
    USHORT          Flags;
    USHORT          Machine;
} WOW64_CPURESERVED;

#define WOW64_CPURESERVED_FLAG_RESET_STATE 1
#define WOW64_TLS_CPURESERVED      1

/* the 64-bit TEB
 * Most of the things are useless for us,
 * while TLS slots is where we park our guest cpu
 */
typedef struct _TEB
{
        BYTE Reserved[0x1480];
        void *TlsSlots[64];
        BYTE Reserved2[0x180c - 0x1680];
        LONG WowTebOffset;
} TEB;
C_ASSERT( offsetof(TEB, TlsSlots) == 0x1480 );
C_ASSERT( offsetof(TEB, WowTebOffset) == 0x180c );

#define __WINE_OPENBSD_TEB_TLS_OFFSET (-0x20LL)

#if defined(__x86_64__) && defined(__WINE_OPENBSD_GS_REPLACE)
static inline TEB * WINAPI NtCurrentTeb(void)
{
    TEB *teb;
    __asm__("movq %%fs:(%1),%0" : "=r" (teb) : "r" (__WINE_OPENBSD_TEB_TLS_OFFSET));
    return teb;
}
/* mostly so I can keep running tests on my local Linux machine */
#else
static inline TEB * WINAPI NtCurrentTeb(void)
{
    TEB *teb;
    __asm__("movq %%gs:0x30,%0" : "=r" (teb));
    return teb;
}
#endif

#define IMAGE_FILE_MACHINE_I386         0x014c

typedef struct _RTL_SRWLOCK {
    void *Ptr;
} RTL_SRWLOCK, *PRTL_SRWLOCK;

#define RTL_SRWLOCK_INIT {0}

/* How Windows calls "this process" and "this thread"
 * when you don't have their actual PTR
 */
#define NtCurrentProcess() ((HANDLE)~(ULONG_PTR)0)
#define NtCurrentThread()  ((HANDLE)~(ULONG_PTR)1)

/* ntdll.dll imports */
NTSYSAPI NTSTATUS WINAPI NtAllocateVirtualMemoryEx(HANDLE,void**,SIZE_T*,ULONG,ULONG,MEM_EXTENDED_PARAMETER*,ULONG);
NTSYSAPI NTSTATUS WINAPI NtClose(HANDLE);
NTSYSAPI NTSTATUS WINAPI NtCreateSection(HANDLE*,ACCESS_MASK,const void*,const LARGE_INTEGER*,ULONG,ULONG,HANDLE);
NTSYSAPI NTSTATUS WINAPI NtFreeVirtualMemory(HANDLE,void**,SIZE_T*,ULONG);
NTSYSAPI NTSTATUS WINAPI NtMapViewOfSectionEx(HANDLE,HANDLE,void**,const LARGE_INTEGER*,SIZE_T*,ULONG,ULONG,MEM_EXTENDED_PARAMETER*,ULONG);
NTSYSAPI NTSTATUS WINAPI NtTerminateProcess(HANDLE,LONG);
NTSYSAPI NTSTATUS WINAPI NtUnmapViewOfSection(HANDLE,void*);
NTSYSAPI void     WINAPI RtlAcquireSRWLockExclusive(RTL_SRWLOCK*);
NTSYSAPI void     WINAPI RtlReleaseSRWLockExclusive(RTL_SRWLOCK*);
NTSYSAPI NTSTATUS WINAPI RtlWow64GetCurrentCpuArea(USHORT*,void**,void**);
NTSYSAPI NTSTATUS WINAPI RtlWow64GetThreadContext(HANDLE, I386_CONTEXT *);
NTSYSAPI NTSTATUS WINAPI RtlWow64SetThreadContext(HANDLE, const I386_CONTEXT *);
NTSYSAPI BOOLEAN  WINAPI RtlIsProcessorFeaturePresent(UINT);


/* wow64.dll imports */
NTSYSAPI NTSTATUS  WINAPI Wow64SystemServiceEx(UINT,UINT*);

/* Wine's entry to Unix libraries (wine/unixlib.h) */
typedef ULONGLONG unixlib_handle_t;
NTSYSAPI extern NTSTATUS (WINAPI *__wine_unix_call_dispatcher)( unixlib_handle_t, unsigned int, void * );

/* Wine debug channels; ntdll does the output, WINEDEBUG selects it */
enum __wine_debug_class
{
    __WINE_DBCL_FIXME,
    __WINE_DBCL_ERR,
    __WINE_DBCL_WARN,
    __WINE_DBCL_TRACE,

    __WINE_DBCL_INIT = 7  /* lazy init flag */
};

struct __wine_debug_channel
{
    unsigned char flags;
    char name[15];
};

# define __WINE_GET_DEBUGGING_TRACE(dbch) ((dbch)->flags & (1 << __WINE_DBCL_TRACE))
# define __WINE_GET_DEBUGGING_WARN(dbch)  ((dbch)->flags & (1 << __WINE_DBCL_WARN))
# define __WINE_GET_DEBUGGING_FIXME(dbch) ((dbch)->flags & (1 << __WINE_DBCL_FIXME))

/* define error macro regardless of what is configured */
#define __WINE_GET_DEBUGGING_ERR(dbch)  ((dbch)->flags & (1 << __WINE_DBCL_ERR))

#define __WINE_GET_DEBUGGING(dbcl,dbch)  __WINE_GET_DEBUGGING##dbcl(dbch)

#define __WINE_DPRINTF(dbcl,dbch) \
  do { if(__WINE_GET_DEBUGGING(dbcl,(dbch))) { \
       struct __wine_debug_channel * const __dbch = (dbch); \
       const enum __wine_debug_class __dbcl = __WINE_DBCL##dbcl; \
       __WINE_DBG_LOG

#define __WINE_DBG_LOG(...) \
   wine_dbg_log( __dbcl, __dbch, __func__, __VA_ARGS__); } } while(0)

#define __WINE_PRINTF_ATTR(fmt,args) __attribute__((format (printf,fmt,args)))

NTSYSAPI unsigned char __wine_dbg_get_channel_flags( struct __wine_debug_channel *channel );
NTSYSAPI int __wine_dbg_output( const char *str );
NTSYSAPI int __wine_dbg_header( enum __wine_debug_class cls, struct __wine_debug_channel *channel,
                                const char *function );
NTSYSAPI int _vsnprintf(char*,size_t,const char*,va_list) __WINE_PRINTF_ATTR(3, 0);

static int wine_dbg_vprintf( const char *format, va_list args ) __WINE_PRINTF_ATTR(1,0);
static inline int wine_dbg_vprintf( const char *format, va_list args )
{
    char buffer[1024];

    _vsnprintf( buffer, sizeof(buffer), format, args );
    buffer[sizeof(buffer) - 1] = 0;
    return __wine_dbg_output( buffer );
}

static int wine_dbg_vlog( enum __wine_debug_class cls,
                          struct __wine_debug_channel *channel, const char *func,
                          const char *format, va_list args ) __WINE_PRINTF_ATTR(4,0);
static inline int wine_dbg_vlog( enum __wine_debug_class cls,
                                 struct __wine_debug_channel *channel,
                                 const char *function, const char *format, va_list args )
{
    int ret;

    if (*format == '\1')  /* special magic to avoid standard prefix */
    {
        format++;
        function = NULL;
    }
    if ((ret = __wine_dbg_header( cls, channel, function )) != -1) ret += wine_dbg_vprintf( format, args );
    return ret;
}

static int wine_dbg_log( enum __wine_debug_class cls,
                         struct __wine_debug_channel *channel, const char *func,
                         const char *format, ... ) __WINE_PRINTF_ATTR(4,5);
static inline int wine_dbg_log( enum __wine_debug_class cls,
                                struct __wine_debug_channel *channel,
                                const char *function, const char *format, ... )
{
    va_list args;
    int ret;

    va_start( args, format );
    ret = wine_dbg_vlog( cls, channel, function, format, args );
    va_end( args );
    return ret;
}

#define WINE_DEFAULT_DEBUG_CHANNEL(ch) \
    static struct __wine_debug_channel __wine_dbch_##ch = { 0xff, #ch }; \
    C_ASSERT(sizeof(#ch) <= sizeof(__wine_dbch_##ch.name)); \
    static struct __wine_debug_channel * const __wine_dbch___default = &__wine_dbch_##ch

#define WINE_TRACE                 __WINE_DPRINTF(_TRACE,__wine_dbch___default)
#define WINE_WARN                  __WINE_DPRINTF(_WARN,__wine_dbch___default)
#define WINE_FIXME                 __WINE_DPRINTF(_FIXME,__wine_dbch___default)
#define WINE_ERR                   __WINE_DPRINTF(_ERR,__wine_dbch___default)

#define TRACE                      WINE_TRACE
#define WARN                       WINE_WARN
#define FIXME                      WINE_FIXME
#define ERR                        WINE_ERR

#endif /* CR86DLL_WOW64_NT_H */
