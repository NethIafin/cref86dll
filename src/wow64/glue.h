/*
 * CREF86CPU entry to and exits from translated code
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

#ifndef CR86DLL_WOW64_GLUE_H
#define CR86DLL_WOW64_GLUE_H

struct cr86_cpu;

void cr86_run( struct cr86_cpu *cpu ) __attribute__((noreturn));
unsigned long long cr86_call_host( struct cr86_cpu *cpu, void *fn, unsigned long long a1,
        unsigned long long a2, unsigned long long a3 );

/* labels inside cr86_run that translated code jumps to */
extern char cr86_exit_direct[], cr86_exit_indirect[], cr86_exit_unsupported[];
/* label that we shouldn't reach */
extern char cr86_fault_unwind[];

#endif /* CR86DLL_WOW64_GLUE_H */
