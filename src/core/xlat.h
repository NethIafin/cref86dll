/*
 * CREF86CPU translated blocks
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

#ifndef CR86_CORE_XLAT_H
#define CR86_CORE_XLAT_H

#include <stdint.h>

/* the translation of guest code starting at eip */
struct cr86_block
{
        uint32_t eip;
        uintptr_t code;                 /* the location in the host */
        uintptr_t ibl_code;             /* the same after a check that r10d is eip */
        struct cr86_block *hash_next;
};

int cr86_xlat_init( uintptr_t exit_direct, uintptr_t exit_indirect, uintptr_t exit_unsupported );
struct cr86_block *cr86_translate( uint32_t eip );
void cr86_link( uintptr_t site, const struct cr86_block *to );
void cr86_ibl_add( const struct cr86_block *block );

struct cr86_block *cr86_block_lookup( uint32_t eip );
struct cr86_block *cr86_block_alloc( void );
void cr86_block_add( struct cr86_block *block );

#endif /* CR86_CORE_XLAT_H */
