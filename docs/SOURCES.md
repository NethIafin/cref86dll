# Sources

Every chapter lists its sources under each block. This file says what each kind of source is, which version was used, and its license.

## Wine

- Repository: Wine's git repository (gitlab.winehq.org/wine/wine).
- Version: tag `wine-11.23` (commit `6a4bd25bb98`). Paths and line numbers without "fork" refer to it.
- License: LGPL-2.1-or-later. The code blocks in chapter 2 are verbatim quotes from it (`dlls/wow64/syscall.c`, `include/winternl.h`, `dlls/ntdll/loader.c`, `dlls/wow64cpu/wow64cpu.spec`).
- The OpenBSD fork: branch `openbsd-master` at `81a0c6233f3` ("ntdll: added wow64 fs32 selector bypass", 2026-12-04). It is cited as "OpenBSD fork". It changes some cited files; see the README.
- Files read: `dlls/wow64/{syscall,virtual,process,file,system}.c`, `dlls/wow64/wow64_private.h`, `dlls/wow64cpu/{cpu.c,wow64cpu.spec}`, `dlls/ntdll/{process,loader,unwind,signal_i386,signal_x86_64,signal_arm64ec,sync}.c`, `dlls/ntdll/{ntdll.spec,ntsyscalls.h}`, `dlls/ntdll/unix/debug.c`, `server/thread.c`, `dlls/ntdll/unix/{signal_x86_64,signal_arm64,thread,virtual,process,env,system}.c`, `dlls/ntdll/unix/unix_private.h`, `dlls/kernelbase/memory.c`, `include/{winternl,winnt}.h`, `include/ddk/wdm.h`, `include/wine/asm.h`, `server/ptrace.c`, `configure.ac` (fork).

## OpenBSD

- Repository: `openbsd/src` (the GitHub mirror of OpenBSD's CVS tree), commit `5aaa8357582` (2026-11-24).
- License: BSD/ISC-style. Only facts and file/line pointers are used; no OpenBSD code is quoted.
- Files read: `sys/arch/amd64/amd64/{machdep,trap,pmap,cpu,sys_machdep}.c`, `sys/arch/amd64/include/{segments,tcb}.h`, `sys/uvm/{uvm_mmap,uvm_io}.c`, `sys/uvm/uvm_extern.h`, `sys/sys/{syscall_mi,exec_elf}.h`, `sys/kern/{exec_elf,kern_exec,sys_process}.c`, `lib/libc/arch/amd64/SYS.h`, and for the i386 reference `sys/arch/i386/i386/{machdep,trap}.c`, `sys/arch/i386/include/vmparam.h`.
- Commits cited: `073d4874bad` (2024-02-25, 32-bit user code selector and compat syscall stub deleted), `45cb136957d` (2010-10-26, LDT support removed).

## The OpenBSD Wine port

- The update of the port `emulators/wine` from 11.20p5 to 11.23. Used only for two facts: the port sets `USE_NOBTCFI = Yes`, and it drops `USE_WXNEEDED`.

## Intel 64 and IA-32 Architectures Software Developer's Manual

- Combined volumes 1-4, order number 325462-093US, September 2026, from Intel's public documentation site. Line numbers given as ":NNNN in the text" refer to a plain-text extract of that PDF.
- Cited by volume, section, table and instruction page. Used for single-instruction facts (encodings, what an instruction does in each mode) and for the processor rules on memory ordering and code modification. Short phrases are quoted in source lists only.
- Section numbers were checked against the extract. The extract misprints some EVEX headings as "1.7.x"; the table of contents has them as §2.7.x (Table 2-34).
- AMD's APM was not used: the public download links returned HTML pages instead of the PDFs.

## Other software used as a reference

- Proton 10.0 (Valve): its `files/bin-wow64` WoW64 Wine is named in 8.5 as a wow64cpu build to compare with. No Proton code was read.

## Public knowledge, not tied to one document

- The Windows x64 calling convention (argument registers, volatile and non-volatile registers, shadow space, stack alignment, DF clear at calls).
- General binary translation and JIT terms named in 3.9 (translate on first execution, block chaining, traces, inline caches, shadow return stacks, dead-flag elimination).
