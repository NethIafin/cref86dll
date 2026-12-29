/*
 * Inline assembly support from Wine sources
 *
 * From Wine's include/wine/asm.h (wine-11.23), December 2026
 *
 * Copyright 2019 Alexandre Julliard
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

#ifndef CR86DLL_WOW64_ASM_H
#define CR86DLL_WOW64_ASM_H

# define __ASM_NAME(name) name
# define __ASM_LOCAL_LABEL(label) ".L" label
# define __ASM_SEH(str) str
# define __ASM_FUNC_TYPE(name) ".def " name "\n\t.scl 2\n\t.type 32\n\t.endef"
# define __ASM_GLOBL(name) ".globl " name "\n" name ":"
# define __ASM_FUNC_SECTION(name) ".text"
# define __ASM_FUNC_ALIGN ".align 4"

#define __ASM_DEFINE_FUNC(name,code)  \
    asm( __ASM_FUNC_SECTION(name) "\n\t" \
         __ASM_FUNC_ALIGN "\n\t" \
         __ASM_FUNC_TYPE(name) "\n" \
         __ASM_GLOBL(name) "\n\t" \
         __ASM_SEH(".seh_proc " name "\n\t") \
         code "\n\t" \
         __ASM_SEH(".seh_endproc\n\t"));

#define __ASM_GLOBAL_FUNC(name,code) __ASM_DEFINE_FUNC(__ASM_NAME(#name),code)

#endif /* CR86DLL_WOW64_ASM_H */
