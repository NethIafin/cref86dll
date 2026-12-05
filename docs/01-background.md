# 1. Background: why OpenBSD needs a translating CPU DLL

## 1.1 How Wine runs 32-bit code on a 64-bit host

A WoW64 process in Wine is a 64-bit process. The 64-bit `ntdll.dll` starts first. For a 32-bit main image it loads `wow64.dll`. That in turn loads a CPU DLL and `wow64win.dll` from the 64-bit system directory, then runs the thread's 32-bit code through the CPU DLL. The 32-bit `ntdll.dll` and every other 32-bit DLL are ordinary PE files mapped below 4 GB in the same address space. When 32-bit ntdll makes a system call, it does not enter the kernel. It jumps to an address the CPU DLL handed out. The CPU DLL then calls `Wow64SystemServiceEx`, which converts the arguments and calls the 64-bit `Nt*` function.

The CPU DLL's name comes from the registry: the default value of `HKLM\Software\Microsoft\Wow64\x86`. Without that value it is `wow64cpu.dll`, or `xtajit.dll` when the native machine is ARM64. So Wine already expects that the CPU DLL can be an emulator. On ARM64 hosts it has to be one.

Sources:
- `dlls/wow64/syscall.c:990-1072` (`process_init`: loads the CPU DLL, resolves its exports, calls `BTCpuProcessInit`, stores the entry addresses into 32-bit ntdll)
- `dlls/wow64/syscall.c:917-953` (`get_cpu_dll_name`: registry key, defaults `wow64cpu.dll` / `xtajit.dll`)
- `dlls/wow64/syscall.c:1075-1126` (`thread_init`), `:1492-1501` (`Wow64LdrpInitialize`: process init, thread init, then `cpu_simulate`)
- `dlls/wow64/syscall.c:1208-1222` (`Wow64SystemServiceEx`)

## 1.2 What wow64cpu.dll does on Linux

`wow64cpu.dll` does no emulation. The CPU runs the 32-bit code itself, in a 32-bit code segment:

- It enters 32-bit code with a far jump through a far pointer whose selector is Wine's 32-bit code selector, or with `iretq` when the whole context must be loaded.
- Before an `iretq` entry it loads `%fs` with the 32-bit TEB's selector, so `fs:` accesses in 32-bit code reach the 32-bit TEB.
- 32-bit ntdll leaves again through a small thunk: a far jump to the 64-bit code selector, into `syscall_32to64` or `unix_call_32to64`.

So wow64cpu needs two things from the OS: a 32-bit user code segment, and a segment descriptor whose base is the 32-bit TEB. Wine gets the second one from an LDT entry, or on Linux from a GDT TLS slot.

Sources:
- `dlls/wow64cpu/cpu.c:173-233` (`syscall_32to64`: `ljmp` at :213, `%fs` load at :222, `iretq` at :232)
- `dlls/wow64cpu/cpu.c:241-273` (`unix_call_32to64`), `:279-296` (`BTCpuSimulate`)
- `dlls/wow64cpu/cpu.c:304-350` (`BTCpuProcessInit` builds the two far-jump thunks with the 64-bit selector, :338-348)
- `dlls/ntdll/unix/signal_x86_64.c:2640-2670` (`ldt_set_entry`: Linux, macOS and FreeBSD only)

## 1.3 What OpenBSD/amd64 does not have

- **No 32-bit user code segment.** The GDT holds the null descriptor, kernel code, kernel data, user data and user 64-bit code, nothing else. The 32-bit user code selector (`GUCODE32_SEL`) and the compat syscall entry were deleted on 2024-02-25 ("We don't do compat32").
- **No LDT.** It was removed in 2010: the kernel loads a null LDT selector and the table is gone. The `AMD64_{GET,SET}_LDT` sysarch calls had never been implemented; the same commit deleted their defines. The only amd64 `sysarch` operation left is `AMD64_IOPL`.
- **A far transfer to any other selector faults.** It raises #GP. The kernel delivers a user-mode protection fault as SIGSEGV.
- **`%fs` belongs to libc.** On OpenBSD/amd64 the `%fs` base is the thread's TCB. libc reaches `errno` through it, and only the kernel sets it (`__set_tcb`). Loading any selector into `%fs`, as wow64cpu does, would replace that base.

Wine's own WoW64 setup on OpenBSD would call `ldt_alloc_entry` for the 32-bit `%fs` selector, and `ldt_set_entry` prints "No LDT support on this platform" and exits. The OpenBSD fork avoids that path by giving `fs32_sel` a non-zero placeholder value (`0xbd`). Wine then uses that value as the FS selector it reports in 32-bit contexts and never asks for an LDT entry.

Result: wow64cpu.dll cannot work on OpenBSD in any form. Something has to run the 32-bit instructions as 64-bit code. That is the job of a translating CPU DLL. With the fork's placeholder, the CPU DLL and the registry value of 1.1 are all that a WoW64 build of the fork needs for it.

Sources:
- OpenBSD `sys/arch/amd64/include/segments.h:254-258` (GDT selectors), `sys/arch/amd64/amd64/machdep.c:748,751` (user `%cs`/`%ss` are `GUCODE_SEL`/`GUDATA_SEL`)
- OpenBSD commit `073d4874bad` (2024-02-25, "delete the Xsyscall32 stub and UCODE32 selector"), commit `45cb136957d` (2010-10-26, LDT removed, defines of the unimplemented sysarch LDT calls deleted)
- OpenBSD `sys/arch/amd64/amd64/sys_machdep.c:94` (`AMD64_IOPL`, the only case)
- OpenBSD `sys/arch/amd64/amd64/trap.c:616-620` (user `T_PROTFLT` → SIGSEGV)
- OpenBSD `lib/libc/arch/amd64/SYS.h:64` (`errno` through `%fs`), `sys/arch/amd64/include/tcb.h:25-28,50`
- `dlls/ntdll/unix/signal_x86_64.c:2704-2716` (`signal_alloc_thread`: LDT entry only when `fs32_sel` is 0), `:2667-2669` (the exit)
- OpenBSD fork `dlls/ntdll/unix/signal_x86_64.c:2985-2986` (`fs32_sel = 0xbd`, commit `81a0c6233f3`)

## 1.4 Why a translator and not an interpreter

The guest is x86 and the host is x86-64. Most 32-bit instructions mean the same thing in 64-bit mode, once a few encoding details are adjusted (chapter 5). So most of the guest's code can run as nearly the same machine code. The flags come out right because the host computes them with the same instructions. Memory ordering is x86's on both sides, so no fences are needed. An interpreter would throw all of that away. A translator that copies and adjusts instructions keeps most of the native speed.

Sources:
- Intel SDM Vol. 2D Appendix A, Tables A-2 and A-3 (most entries carry no 64-bit-mode superscript)
- Intel SDM Vol. 3A §11.2 "Memory Ordering" and §11.2.2 (one ordering model for the processor; it is not tied to the operating mode, so guest and host code see the same rules)
