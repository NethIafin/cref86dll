/*
 * CREF86CPU code cache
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
 * Translated code lives in one block of memory.
 * We append any code: reserve room, write, and then commit where it ends.
 * This does not help with the guest code. Our code is W^X, but
 * the guest code can be still modifiable, so don't mix these two.
 * We are solving the question of where to put already JITted code.
 *
 * Just so we are clear, the W^X enforcement is fully on cr86_os_map_code,
 * but here we are doing our best to make cr86_os_map_code's life as easy as possible
 */

#include "cache.h"
#include "os.h"

#define PAGE_SHIFT      12

static uint8_t *cache_rw, *cache_rx;
static size_t cache_size, cache_used;

int cr86_cache_init( size_t size )
{
        if (cr86_os_map_code( size, &cache_rw, &cache_rx )) return -1;
        cache_size = size;
        cache_used = 0;
        return 0;
}

/* where size bytes of code can be written, or NULL if the cache is full */
uint8_t *cr86_cache_reserve( size_t size )
{
        if (size > cache_size - cache_used) return NULL;
        return cache_rw + cache_used;
}

/* the code written since the last reserve ends at end */
void cr86_cache_commit( uint8_t *end )
{
        cache_used = end - cache_rw;
}

/* what to add to a writable address to get the address the code runs at */
intptr_t cr86_cache_rx_delta( void )
{
        return cache_rx - cache_rw;
}

size_t cr86_cache_pages( void )
{
        return cache_size >> PAGE_SHIFT;
}

/* the page of the cache an executable address is in, or -1 */
long cr86_cache_page( uintptr_t rx )
{
        if (rx < (uintptr_t)cache_rx || rx - (uintptr_t)cache_rx >= cache_size) return -1;
        return (rx - (uintptr_t)cache_rx) >> PAGE_SHIFT;
}
