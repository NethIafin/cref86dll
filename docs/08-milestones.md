# 8. Milestones and testing

An order of work in which each step can be checked before the next one starts.

## 8.1 Milestones

| # | Goal | Done when | Exercises |
|---|---|---|---|
| M0 | A CPU DLL Wine loads | A WoW64 build of the OpenBSD fork (with the `fs32_sel` placeholder) loads the DLL through the registry value in a new prefix. Every required export exists. `BTCpuProcessInit` and `BTCpuThreadInit` log, and `BTCpuSimulate` logs the first guest EIP (32-bit `LdrInitializeThunk`) and stops the process cleanly. | 2.1-2.6, pitfalls 11, 12, 41 |
| M1 | Decoder and single instructions | Every instruction class of chapter 5 runs through translation and matches the i386 reference on hand-written tests (8.3). | chapter 5 |
| M2 | `cmd.exe /c ver` from syswow64 | Prints the Windows version and exits 0. | blocks, dispatcher, Wine calls (4.5), `fs:`, stack, first exceptions |
| M3 | `wineboot -u` | Ends cleanly in a new prefix. syswow64 is filled and the 32-bit COM classes are registered (`Wow6432Node\CLSID`). No guest faults in the log. | DLL load and unload (6.4), callbacks, many short processes |
| M4 | Exceptions | Guest SEH sees the right code, address and context for INT3, INT n, divide by zero, access violation (read, write, execute), guard page, stack overflow, invalid opcode and privileged instruction. `RtlUnwind` and `NtContinue` back into guest code work. | 4.7, 5.9, pitfalls 6-8, 44 |
| M5 | A DirectDraw game with sound | A 32-bit DirectDraw game plays, with sound through sndio. Include one whose threads suspend each other. | window procedure callbacks, threads, timers, audio thunks, speed, a thread suspending another (pitfall 43) |
| M6 | Installers | An Inno Setup installer that downloads large files over HTTP and unpacks them with 7-Zip finishes with byte-identical data. An MSI installs. | wininet/winsock with blocking calls and suspends (pitfall 1), many threads |
| M7 | .NET | Wine Mono's 32-bit JIT runs a WinForms program. Microsoft's .NET Framework 3.5 SP1 installs (setup, MSI, ngen all report success) and a 32-bit .NET 2.0 program runs on Microsoft's CLR. | JIT code through flush notifications (6.4), heavy threading, exception-heavy code |
| M8 | Robustness | Self-modifying code without flushes, single-stepping (TF), asynchronous suspension with context changes, a full cache, cross-process writes: each either works or fails in a documented way. | 4.8, 6.3-6.5 |

M2 to M7 are the five success criteria of the README. M8 has limits that a CPU DLL cannot close on its own. Document them as known gaps: writes from 64-bit processes, and writes without a flush into code on pages that are not writable (6.5); suspends from other processes and `NtSuspendProcess` (4.8); and the delay of cross-process items (6.5). Those are taken only at Wine calls and when a simulation level starts, so a process whose threads make no Wine calls for a while runs that long on stale code.

Sources:
- `dlls/wow64/syscall.c:917-953` (M0: the registry value that selects the CPU DLL)
- the M8 limits: the sources of 4.8 and 6.5

## 8.2 Setting up a test prefix

1. Build the fork for both architectures (`--enable-archs=i386,x86_64` with an i386 PE compiler). A later x86-64-only configure drops the i386 side again.
2. Create a prefix with wow64cpu kept out of the first run, set `HKLM\Software\Microsoft\Wow64\x86` to the CPU DLL's name, put the DLL into `system32`, and update the prefix in bootstrap mode (`WINEBOOTSTRAPMODE=1`, pitfalls 11 and 12).
3. Keep test prefixes apart from everyday ones. Snapshot a prefix before a big change (Wine Mono → .NET Framework). Restoring is faster than reinstalling.

Sources:
- `configure.ac:19` (`--enable-archs`)
- `dlls/wow64/syscall.c:917-953`, `dlls/ntdll/unix/process.c:304-308`, `dlls/ntdll/unix/env.c:1949-1951`

## 8.3 Comparing against real i386 hardware

Windows behaviour is the goal, but for single instructions the best reference is a real 32-bit x86 CPU. An OpenBSD/i386 virtual machine under vmd on the same host runs 32-bit code natively on the same CPU, so even "undefined" flags match.

Two kinds of tests:

- **Hand-written tests**, one per instruction class or corner (BCD over all inputs, stack instructions with faults, `fs:` forms, 16-bit forms, LOCK, ENTER levels, remapped code), each printing a report of registers, flags and faults.
- **Random instruction tests**: many small cases of random instructions with random register and flag values; a fault ends a case and the next one starts. The same cases run natively in the VM and through the translator, and the reports are compared case by case, matching each fault to the case whose code holds its EIP (so one extra or missing fault does not shift every later case).

**Known differences** come from OpenBSD/i386, not from the CPU, and the comparison must expect them:

- OpenBSD/i386's user data segment, and the initial `%fs` and `%gs` segments, end at the top of user space, below 4 GB, so higher accesses raise #GP there;
- writes through `cs:` raise #GP natively;
- OpenBSD/i386 has a user gate for vector 4, so `int 4` acts like INTO there;
- natively every page fault needs ESP in MAP_STACK memory, so a native test runner must give its test stacks MAP_STACK.

Sources:
- OpenBSD `sys/arch/i386/i386/machdep.c:3119-3120` (user data segment limit), `:2911-2914` (initial `%fs`/`%gs` limits), `sys/arch/i386/include/vmparam.h:95` (`VM_MAXUSER_ADDRESS`), `sys/arch/i386/i386/machdep.c:3139` (vector 4), `sys/arch/i386/i386/trap.c:415-417` (MAP_STACK check)
- Intel SDM Vol. 3A §6.3 (limit checking), §6.4 (type checking: no writes into code segments)
- OpenBSD manual pages vmd(8), vm.conf(5)

## 8.4 Measuring speed

Measure translated code and the Wine-call path separately, in wall-clock time:

- a CPU-bound loop, for example `for /L` in 32-bit `cmd.exe`;
- a loop of commands that are mostly Wine calls, for example `dir /s`.

Wine's start-up is part of every run; run long enough that it does not dominate. Keep the translator's statistics (3.9) next to the times: blocks translated, dispatcher entries, indirect-table misses, helper calls, dropped blocks.

Sources:
- general benchmarking practice (no specific source)

## 8.5 Telling translator bugs from other bugs

A failure under a new CPU DLL is not necessarily the translator's. Ways to tell:

- **Run the same program as 64-bit** where possible. A .NET program marked 32BITREQUIRED runs on the 64-bit runtime, without the CPU DLL, from a copy with that flag cleared in its CLI header. A failure that stays is not the translator's.
- **Run it on a wow64cpu build.** A WoW64 Wine on Linux runs 32-bit code through wow64cpu: the same Wine path, with the real CPU. Proton 10 ships one as `files/bin-wow64`; its `files/bin` Wine is the classic 32-bit one, a different path. A crash that happens there too is not the translator's. The same build is a good reference for exception records (5.9) and single-stepping (pitfall 46).
- **List where every thread is when a program hangs.** A 64-bit helper started with the same Wine and prefix can open each thread of the 32-bit process and print its native RIP with the module it lies in, plus the CPU area's 32-bit EIP. Addresses inside Wine's own DLLs map to source lines with `llvm-addr2line` (image base plus offset). The program's own code stays a black box.
- **Trace the Wine side** (`+seh`, `+relay`, or the channels of the failing subsystem) and compare the 32-bit calls with what the program should do.
- **Check the environment.**
  - Programs started from an ssh session may lack GPU access and fall back to software rendering.
  - With the pulse driver they also have no sound without `XDG_RUNTIME_DIR`, which shows as a DirectSound error box, not a crash.
  - Installers that check the network depend on outside sites, which may be down.

Sources:
- `include/winnt.h:4094` (`COMIMAGE_FLAGS_32BITREQUIRED`)
- `dlls/wow64/syscall.c:917-953` (without the registry value, the CPU DLL is wow64cpu)
- `dlls/ntdll/unix/debug.c:125`, `:184-186` (`WINEDEBUG` channels)
- Proton 10.0 release layout (`files/bin-wow64`, `files/bin`)
