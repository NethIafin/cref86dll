/*
 * CREF86CPU implementations of abstraction methods from os.h
 * for Wine wow64cpu.dll like approach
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
#include "os.h"

WINE_DEFAULT_DEBUG_CHANNEL(cref86cpu);

/* nothing of cref86cpu's cache goes below 4 GB
 * this way we can clearly separate guest memory (application)
 * from host memory (code caches, etc)
 */
static MEM_ADDRESS_REQUIREMENTS above_4gb = { (void *)0x100000000, NULL, 0 };

static NTSTATUS map_view( HANDLE section, SIZE_T size, ULONG protect, void **addr )
{
        MEM_EXTENDED_PARAMETER param = { 0 };
        NTSTATUS status;

        param.Type = MemExtendedParameterAddressRequirements;
        param.Pointer = &above_4gb;
        *addr = NULL;
        status = NtMapViewOfSectionEx( section, NtCurrentProcess(), addr, NULL, &size, 0, protect, &param, 1 );

        return status;
}

void *cr86_os_alloc( size_t size )
{
        MEM_EXTENDED_PARAMETER param = { 0 };
        SIZE_T alloc_size = size;
        void *ptr = NULL;
        NTSTATUS status;

        param.Type = MemExtendedParameterAddressRequirements;
        param.Pointer = &above_4gb;
        status = NtAllocateVirtualMemoryEx( NtCurrentProcess(), &ptr, &alloc_size, MEM_RESERVE | MEM_COMMIT,
                PAGE_READWRITE, &param, 1 );

        return status ? NULL : ptr;
}

void cr86_os_free( void *ptr )
{
        SIZE_T size = 0;

        NtFreeVirtualMemory( NtCurrentProcess(), &ptr, &size, MEM_RELEASE );
}

int cr86_os_map_code( size_t size, uint8_t **rw, uint8_t **rx )
{
        LARGE_INTEGER max;
        HANDLE section;
        NTSTATUS status;

        max.QuadPart = size;
        if ((status = NtCreateSection( &section, SECTION_MAP_READ | SECTION_MAP_WRITE | SECTION_MAP_EXECUTE,
                        NULL, &max, PAGE_EXECUTE_READWRITE, SEC_COMMIT, NULL )))
        {
                ERR( "can't create the code section: %#lx\n", status );
                return -1;
        }
        if (!(status = map_view( section, size, PAGE_READWRITE, (void **)rw )) &&
            (status = map_view( section, size, PAGE_EXECUTE_READ, (void **)rx )))
                NtUnmapViewOfSection( NtCurrentProcess(), *rw );
        NtClose( section );
        if (status)
        {
                ERR( "can't map the code section: %#lx\n", status );
                return -1;
        }
        TRACE( "%#Ix bytes, writable at %p, executable at %p\n", size, *rw, *rx );
        return 0;
}
