/*
 * CREF86CPU guest CPU state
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

#ifndef CR86_CORE_CPU_H
#define CR86_CORE_CPU_H

#include <stdint.h>

/* guest general registers
 * in the Intel order */
enum cr86_gpr
{
        CR86_EAX, CR86_ECX, CR86_EDX, CR86_EBX, CR86_ESP, CR86_EBP, CR86_ESI, CR86_EDI
};

/* each "cr86_cpu" is a state of the cpu in a guest thread */
struct cr86_cpu
{
        uint32_t gpr[8];        /* enum cr86_gpr */
        uint32_t eip;
        uint32_t eflags;
};

#endif /* CR86_CORE_CPU_H */
