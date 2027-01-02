/*
 * CREF86CPU code block table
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
 * The translated blocks, found by guest address through a hash table.
 *
 * Each page knows the first block that reaches into it, and blocks after
 * it follow the cache order.
 *
 * No ability to free blocks yet.
 */

#include "cache.h"
#include "os.h"
#include "xlat.h"

#define HASH_BITS       16
#define CHUNK_SIZE      0x10000

static struct cr86_block *hash_table[1 << HASH_BITS];
static struct cr86_block **page_blocks;
static struct cr86_block *last_block;
static uint8_t *chunk;
static size_t chunk_left;

int cr86_block_init( void )
{
        page_blocks = cr86_os_alloc( cr86_cache_pages() * sizeof(*page_blocks) );
        return page_blocks ? 0 : -1;
}

/*
 * we use xor fold here because in our case code blocks live close together
 * and my favourite pick of choice - fibonacci hashing that I used in wine
 * doens't work that well when code is clustered ina few continuous regions
 */
static unsigned int hash( uint32_t eip )
{
        return (eip ^ (eip >> HASH_BITS)) & ((1 << HASH_BITS) - 1);
}

struct cr86_block *cr86_block_lookup( uint32_t eip )
{
        struct cr86_block *block;
        /* funny trick to traverse a hash table */
        for (block = hash_table[hash( eip )]; block; block = block->hash_next)
                if (block->eip == eip) return block;
        return NULL;
}

/* allocate me some block, now with enough space for <count> map entries
 * might also return NULL if it failed to allocate
 */
struct cr86_block *cr86_block_alloc( unsigned int count )
{
        size_t size = (sizeof(struct cr86_block) + count * sizeof(struct cr86_insn_map) + 7) & ~(size_t)7;
        struct cr86_block *block;

        if (size > chunk_left)
        {
                if (!(chunk = cr86_os_alloc( CHUNK_SIZE ))) return NULL;
                chunk_left = CHUNK_SIZE;
        }
        block = (struct cr86_block *)chunk;
        chunk += size;
        chunk_left -= size;
        return block;
}

/* blocks are added in the order of their code in the cache */
void cr86_block_add( struct cr86_block *block )
{
        unsigned int h = hash( block->eip );
        long page, last = cr86_cache_page( block->code_end - 1 );

        block->hash_next = hash_table[h];
        hash_table[h] = block;
        if (last_block) last_block->cache_next = block;
        last_block = block;
        for (page = cr86_cache_page( block->ibl_code ); page <= last; page++)
                if (!page_blocks[page]) page_blocks[page] = block;
}

static struct cr86_block *block_at( uintptr_t rx )
{
        long page = cr86_cache_page( rx );
        struct cr86_block *block;

        if (page < 0) return NULL;
        for (block = page_blocks[page]; block && block->ibl_code <= rx; block = block->cache_next)
                if (rx < block->code_end) return block;
        return NULL;
}

/* the guest instruction whose translation the executable address rx is in.
 * Returns 0 if it's not in any translated code (so it was a host error) */
int cr86_guest_eip( uintptr_t rx, uint32_t *eip )
{
        const struct cr86_block *block;
        unsigned int i = 0;

        cr86_os_lock();
        if ((block = block_at( rx )))
        {
                while (i + 1 < block->count && block->code + block->map[i + 1].host <= rx) i++;
                *eip = block->eip + (block->count ? block->map[i].guest : 0);
        }
        cr86_os_unlock();
        return block != NULL;
}
