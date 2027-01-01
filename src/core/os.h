/*
 * CREF86CPU: host abstraction layer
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

#ifndef CR86_CORE_OS_H
#define CR86_CORE_OS_H

#include <stddef.h>
#include <stdint.h>

/*
 * Abstraction layer methods - these are implemented in wow64
 * converting wine wow64cpu conventions and surrounding infrastructure
 * into our platform agnostic code. Like a lot of things, this saves us
 * a lot of headache and maybe someday Linux and others will move away
 * from supporting 32 bit mode completely and this will save people from
 * rewriting all the stuff.
 */

/* zeroed pages, or NULL */
void *cr86_os_alloc( size_t size );
void cr86_os_free( void *ptr );

/* size bytes mapped twice, writable at *rw and executable at *rx
 * *rw and *rx ranges cannot intersect to keep W^X.
 * Returns 0 on success */
int cr86_os_map_code( size_t size, uint8_t **rw, uint8_t **rx );

/* very simple (for core side) implementation - only one thread can enter this block
 * use with care or get deadlocked
 */
void cr86_os_lock( void );
void cr86_os_unlock( void );

struct cr86_cpu;

/* helper for us to show to the developer what couldn't be converted */
void cr86_os_unsupported( struct cr86_cpu *cpu, const uint8_t *bytes, unsigned int len )
        __attribute__((noreturn));

/* the guest goes to cpu->eip: 1 if the host handled that address itself
 * (an entry into the host) and moved cpu->eip to where the guest goes on */
int cr86_os_target( struct cr86_cpu *cpu );

/* panic and crash. Very useful */
void cr86_os_fatal( const char *what ) __attribute__((noreturn));

/* trace */
void cr86_os_trace( const char *what );

#define UNSUPPORTED(CONDITION, VALUE) \
    if (CONDITION) { cr86_os_trace("unsupported reason:" #CONDITION); return (VALUE); }

#endif /* CR86_CORE_OS_H */
