# cref86cpu build, for BSD make on OpenBSD.
#
#   make / make dll   build/<arch>/cref86cpu.dll, the WoW64 CPU DLL for Wine
#   make clean	      wipe build/

ARCH!=		uname -m
O=		build/${ARCH}

WARN=		-Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
		-Wno-missing-field-initializers

# The translator core (src/core)
CORE_SRC=	src/core/block.c src/core/cache.c src/core/cpu.c src/core/decode.c \
		src/core/dispatch.c src/core/emit.c src/core/xlat.c
CORE_HDR=	src/core/cache.h src/core/cpu.h src/core/decode.h src/core/emit.h src/core/os.h \
		src/core/x86.h src/core/xlat.h

# cref86cpu.dll (src/wow64). btcpu.c is only a stub until the real btcpu
# lands.
#
# We carry our own copies of the few standard headers we need instead of
# dragging in a whole package for a couple of includes.
PE_SRC=		${CORE_SRC} src/wow64/btcpu.c src/wow64/glue.c src/wow64/os.c
PE_HDR=		src/include/pe/stdarg.h src/include/pe/stdint.h src/include/pe/stddef.h \
		src/include/pe/string.h src/wow64/asm.h src/wow64/glue.h src/wow64/nt.h \
		${CORE_HDR}
PE_LIBS=		${O}/pe/libntdll.a ${O}/pe/libwow64.a
PE_OBJ=		${PE_SRC:%.c=${O}/obj/%.o}
PE_DLL=		${O}/cref86cpu.dll
PE_DLL_TMP=	${O}/obj/cref86cpu.dll
PE_DLL_DEF=		src/wow64/cref86cpu.def

PE_TRIPLE=	x86_64-windows
PE_CFLAGS?=	-O2 -gdwarf-4
PE_CPPFLAGS=	-nostdinc -isystem src/include/pe -Isrc/core

# The OpenBSD fork of Wine finds the TEB at %fs:-0x20 instead of %gs:0x30
# (its include/winnt.h); build for it when building on OpenBSD.
OS!=		uname -s
.if ${OS} == "OpenBSD"
PE_DEFS?=	-D__WINE_OPENBSD_GS_REPLACE
.endif

PE_LDFLAGS=	-fuse-ld=lld -nostdlib -shared \
		-Wl,-noimplib -Wl,-entry:DllMain -Wl,-subsystem:console \
		-Wl,-filealign:0x1000 -Wl,-align:0x1000 -Wl,-driver \
		-Wl,-debug:dwarf

# Grab the newest clang-NN from the llvm package
.if !defined(PE_CC)
PE_CC!=		ls /usr/local/bin/clang-[0-9]* 2>/dev/null | sort -t- -k2 -n | tail -1
.endif

.if !defined(DLLTOOL)
DLLTOOL!=	${PE_CC} -print-prog-name=llvm-dlltool
.endif

# Like Wine, we keep RETGUARD out of the "Windows" side. Only pass the flag
# if this clang actually accepts it for a Windows target.
PE_NORETGUARD!= ${PE_CC} --target=${PE_TRIPLE} \
		-Werror=unused-command-line-argument -fno-ret-protector \
		-c -x c -o /dev/null /dev/null >/dev/null 2>&1 && \
		echo -fno-ret-protector || true

dll: ${PE_DLL}

.for s in ${PE_SRC}
${s:%.c=${O}/obj/%.o}: ${s} ${PE_HDR} Makefile
	@mkdir -p ${.TARGET:H}
	${PE_CC} --target=${PE_TRIPLE} ${PE_NORETGUARD} -fno-strict-aliasing \
	    ${PE_CFLAGS} ${WARN} ${PE_CPPFLAGS} ${PE_DEFS} -c -o ${.TARGET} ${s}
.endfor

# Link into obj/ and only move the DLL into place once it's stamped, so a
# failed check never leaves something that looks finished.
#
# Wine treats a PE DLL as builtin when "Wine builtin DLL" sits right after
# the 64-byte DOS header (same thing winebuild --builtin does). That's 32
# bytes at 0x40, so the PE header (e_lfanew, at 0x3c) has to start at 0x60
# or later or we'd scribble over it.
${PE_DLL}: ${PE_OBJ} Makefile ${PE_DLL_DEF} ${PE_LIBS}
	${PE_CC} --target=${PE_TRIPLE} -o ${PE_DLL_TMP} ${PE_OBJ} ${PE_LIBS} \
	    ${PE_LDFLAGS} -Wl,-def:${PE_DLL_DEF}
	@lfanew=$$(hexdump -s 60 -n 4 -e '1/4 "%u"' ${PE_DLL_TMP}); \
	if [ $$lfanew -lt 96 ]; then \
		echo "${.TARGET:T}: PE header at $$lfanew, no room for the Wine builtin mark" >&2; \
		exit 1; \
	fi
	printf 'Wine builtin DLL\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0' | \
	    dd of=${PE_DLL_TMP} bs=1 seek=64 count=32 conv=notrunc 2>/dev/null
	mv ${PE_DLL_TMP} ${.TARGET}

${O}/pe/libntdll.a: src/wow64/ntdll.def
	@mkdir -p ${O}/pe
	${DLLTOOL} -m i386:x86-64 -d src/wow64/ntdll.def -l ${.TARGET}

${O}/pe/libwow64.a: src/wow64/wow64.def
	@mkdir -p ${O}/pe
	${DLLTOOL} -m i386:x86-64 -d src/wow64/wow64.def -l ${.TARGET}

clean:
	rm -rf build

.PHONY: dll clean
