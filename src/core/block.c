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
 */

#include "os.h"
#include "xlat.h"

#define HASH_BITS       16
#define CHUNK_SIZE      0x10000

static struct cr86_block *hash_table[1 << HASH_BITS];
static struct cr86_block *chunk;
static unsigned int chunk_left;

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

/* allocate me some block */
struct cr86_block *cr86_block_alloc( void )
{
        if (!chunk_left)
        {
                if (!(chunk = cr86_os_alloc( CHUNK_SIZE ))) return NULL;
                chunk_left = CHUNK_SIZE / sizeof(*chunk);
        }
        chunk_left--;
        return chunk++;
}

void cr86_block_add( struct cr86_block *block )
{
        unsigned int h = hash( block->eip );

        block->hash_next = hash_table[h];
        hash_table[h] = block;
}
