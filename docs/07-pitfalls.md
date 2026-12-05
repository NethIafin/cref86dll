# 7. Pitfalls

Numbered so other chapters can point here.

## 7.1 Wine interface and guest state

**1. A Wine call's result lost on a context reset.** If a thread is suspended while inside a Wine call, Wine's suspend handler sets `RESET_STATE` although it wrote back the same context. A dispatcher that stores the call's return value only on the normal path, and reloads the whole CPU area when `RESET_STATE` is set, loses the value: the guest sees EAX = the syscall number. Write the result into the CPU area's `Eax` first, then check the flag, as wow64cpu does. 4.5.
- Sources: `dlls/ntdll/unix/signal_x86_64.c:2588-2597`, `dlls/wow64cpu/cpu.c:198-205`

**2. Guest registers kept in a private copy across a Wine call.** Callbacks and APCs run guest code on the same thread in between (4.6), `NtContinue` and `NtSetContextThread` on the thread itself replace the context, and wow64 writes the CPU area while building exception frames. Anything the translator keeps outside the CPU area across a Wine call goes stale. The synchronisation rule of 3.2 is the fix.
- Sources: `dlls/wow64/syscall.c:676-701,1310-1386,1396-1488`

**3. The guest SS value changed after process start.** wow64 reads the guest's `SegSs` once, right after `BTCpuProcessInit`. When it later builds a guest exception frame, it uses the context's `Esp` only if the low word of `SegSs` still matches. Otherwise it puts the frame at a stack address from the 32-bit TEB. A translator that writes another SS value into the CPU area sends every guest exception frame somewhere else. Keep the selectors Wine put there.
- Sources: `dlls/wow64/syscall.c:1063-1066`, `:195-268` (`call_user_exception_dispatcher`)

**4. Expecting `BTCpuSimulate` to return, or its cleanup to run.** It is left by `longjmp` (callback return), by an `NtContinueEx` that throws away its host frames (APC end), by unwinding (exceptions) and by thread exit. 4.3.
- Sources: `dlls/wow64/syscall.c:644-662,676-701,1272-1286`

**5. The host stack position of a nesting level.** A callback enters `BTCpuSimulate` again further down the host stack. If the outer level's host stack position is stored per thread, the inner level overwrites it, and the outer level resumes on the wrong stack after the callback. Store it per level, or restore it after every Wine call.
- Sources: `dlls/wow64/syscall.c:1396-1488` (`Wow64KiUserCallbackDispatcher` runs the callback through `cpu_simulate` on the same thread)

**6. `BTCpuResetToConsistentState` fixing only half the context.** The 64-bit exception dispatch unwinds from the context and from the machine frame that follows the exception record. wow64cpu rewrites both. If the machine frame still points into the code cache, unwinding fails and the process dies inside exception handling.
- Sources: `dlls/wow64cpu/cpu.c:408-438`

**7. Raising exceptions where the 64-bit unwinder cannot walk.** Translated code has no unwind information. Anything that raises a 64-bit exception and unwinds from inside the code cache (for example a C helper called from translated code that calls `Wow64RaiseException`, or a host fault the CPU DLL does not rewrite) ends in an unwinding failure. Either raise only from C code reached through ordinary calls, or describe the cache to the unwinder. Wine's 64-bit ntdll supports dynamic function tables (`RtlAddFunctionTable`, `RtlAddGrowableFunctionTable`, `RtlInstallFunctionTableCallback`).
- Sources: `dlls/ntdll/ntdll.spec:508-509,838`, `dlls/ntdll/unwind.c:71-172`; `dlls/wow64/syscall.c:1632-1716`

**8. Breakpoint addresses off by one.** With `WOW64_CPUFLAGS_SOFTWARE` set, wow64 subtracts one from `Eip` for `EXCEPTION_BREAKPOINT`. Report breakpoints with `Eip` after the `int3`, as the hardware trap does, or set the flag differently and adjust yourself. Mixing the two gives debuggers and guest SEH the wrong address.
- Sources: `dlls/wow64/syscall.c:259-261`, `:1650-1705`

**9. Stale context of a suspended thread.** 4.8. Any test that reads or sets the contexts of threads while they run translated code shows it at once. Settling suspended threads in the CPU DLL (4.8, option 3) fixes it for suspends from the same process; suspends from other processes still see the stale context.
- Sources: `dlls/ntdll/unix/signal_x86_64.c:2545-2612`, `dlls/ntdll/unix/thread.c:1094-1131`

**10. The C environment inherited from the guest.** When translated code enters C (dispatcher, helpers, Wine), the guest may have DF, AC or TF set, an odd MXCSR (flush-to-zero, other rounding, unmasked exceptions) or an x87 control word with other precision. The guest's XMM0-XMM5 are volatile in the x64 convention, so C code overwrites them. One way: save the whole guest FP state (XSAVE) on every entry to the CPU DLL's own C code, load a clean C environment (DF, AC, TF clear; default MXCSR and x87 control word), and restore the guest state before going back. For Wine calls, give the guest FP state back to the hardware first, because Wine reads FP state from there (3.2).
- Sources: Windows x64 calling convention (public); `dlls/ntdll/unix/signal_x86_64.c:1212-1316`

**11. A new prefix starts 32-bit work before the CPU DLL is chosen.** wow64cpu.dll cannot run on OpenBSD. The first WoW64 run in a prefix already runs 32-bit setup steps, so the registry value that selects the CPU DLL, and the DLL itself, must be in place before that, or the first run has to keep wow64cpu out. With an existing WoW64 build: keep wow64cpu out of the first run (for example with an empty DLL override for it), then put the DLL into `system32`, set the registry value, and repeat the 32-bit setup steps (pitfall 12).
- Sources: `dlls/wow64/syscall.c:917-953`

**12. `wineboot -u` silently skips 32-bit steps.** Wine starts a builtin program without its file only in bootstrap mode. ntdll sets that mode only for its own `wineboot` run on a new or outdated prefix. A plain `wineboot -u` cannot start the 32-bit `rundll32` from a still-empty syswow64, and wineboot ignores the failure. Run it with `WINEBOOTSTRAPMODE=1`.
- Sources: `dlls/ntdll/unix/process.c:304-308`, `dlls/ntdll/unix/env.c:1949-1951`

## 7.2 Instructions

**13. AH, CH, DH, BH next to a REX prefix.** Any instruction that needs REX (ESP mapped to a high register, a scratch register) cannot also name AH..BH; with REX those encodings mean SPL, BPL, SIL, DIL. A copy that adds REX silently changes which register is used. 5.4.
- Sources: Intel SDM Vol. 1 §3.4.1.1

**14. Copying bytes that mean something else in 64-bit mode.** 40-4F are REX. 63 is MOVSXD. 62, C4 and C5 depend on ModRM `mod`. D5 is REX2 on APX CPUs. 82, D6, 27/2F/37/3F, 60/61, 9A/EA, CE, D4 are invalid. 0F 05 is a real system call that OpenBSD kills. F3 0F AE /0-/3 touch libc's FS base. FF /2, FF /4, RET, PUSH, POP and moffs change size. Every opcode needs an explicit class (chapter 5), and the default for anything unknown must be U, never C.
- Sources: Intel SDM Vol. 2D Tables A-1, A-2, A-3; OpenBSD `sys/sys/syscall_mi.h:55-112`

**15. 64-bit address arithmetic on 32-bit addresses.** Without 67, `[ebx+ecx*4+disp]` is computed in 64 bits: no wraparound, and the result can lie above 4 GB in the translator's own memory. And the 32-bit `[disp32]` form means RIP-relative in 64-bit mode. 5.4.
- Sources: Intel SDM Vol. 1 §3.3.7, Vol. 2A §2.2.1.6

**16. "Undefined" flags.** The manual leaves flags undefined after BCD adjustments, AAM/AAD, some shifts and multiplications. Real CPUs set them deterministically, and old code relies on it. Measure the reference CPU; for DAA, DAS, AAA, AAS, AAM and AAD all inputs are few enough to test them all.
- Sources: Intel SDM Vol. 2 instruction pages (flags "undefined")

**17. Stack instruction details.** PUSH ESP stores the old value. POP ESP keeps the loaded value. POP to memory computes an ESP-based address after the increment. A fault part way through a push leaves ESP unchanged. What a POPA or ENTER that faults part way has already changed is not documented: match the reference CPU. 5.6.
- Sources: Intel SDM Vol. 2B PUSH, POP, POPA, ENTER

**18. LOCK.** LOCK on an instruction that cannot take it, or on a register destination, raises #UD. An expansion that moves the memory access to another host instruction must move LOCK with it, and must not add LOCK where the guest had none, except where the hardware locks anyway (XCHG with memory).
- Sources: Intel SDM Vol. 2A LOCK page (:169670 in the text)

**19. `fs:` details.** LEA ignores segments. String instructions take an override only for the DS:ESI operand. FS base plus offset wraps at 4 GB. MASKMOVQ/MASKMOVDQU and XLAT honour the override.
- Sources: Intel SDM Vol. 2 LEA, MOVS/CMPS/LODS, XLAT, MASKMOVQ pages; Vol. 3A §3.4.4

**20. VEX and EVEX bits that 32-bit mode ignores.** B̄ and the top vvvv bit are ignored in 32-bit mode but count in 64-bit mode, and W changes the operand size of some forms only in 64-bit mode. A plain copy of a valid 32-bit VEX instruction can address XMM8-15 or 64-bit registers. 5.11.
- Sources: Intel SDM Vol. 2A §2.3.5.4-§2.3.5.6

**21. x87 pointers hold host values.** FNSTENV, FNSAVE, FXSAVE and XSAVE store the host RIP's low 32 bits, and the host CS or 0 (CPUs with CPUID.07H.00H:EBX[13] = 1 store 0). 5.11.
- Sources: Intel SDM Vol. 1 §8.1.8, §8.1.10, §8.1.11

**22. Transactional memory.** A transaction may abort at any time, so an XBEGIN that aborts at once is correct. XBEGIN's 16-bit form does not mask its fallback to 16 bits, unlike a near jump. 5.8.
- Sources: Intel SDM Vol. 1 §17.3.9 (:22932 in the text), Vol. 2D XBEGIN page (:137839-137840)

**23. 16-bit forms exist.** 66 and 67 forms (16-bit stacks, 16-bit addressing, JCXZ, near calls with 16-bit EIP) are rare in Windows programs, but random-instruction testing (8.3) produces them all. Corners to check against the reference: string operations crossing 64 KB, BT with a register bit offset.
- Sources: Intel SDM Vol. 2A §2.1.5 Table 2-1 (16-bit addressing forms); instruction pages of Jcc, JMP, CALL, RET, LOOP (16-bit operand size masks EIP)

## 7.3 The translator itself

**24. Inserted code that changes guest flags.** An indirect-branch lookup with CMP, a counter with ADD, an address computation with ADD: each destroys the guest's flags, which a later guest instruction reads. Use flag-neutral instructions (LEA, MOV, and JRCXZ/JECXZ, which test only RCX/ECX, where guest ECX lives), or save and restore. 3.5, 3.6.
- Sources: Intel SDM Vol. 2 LEA, MOV, JrCXZ ("Flags Affected: None")

**25. Freeing a block that a thread is still in.** After invalidation another thread can still be executing the old block, or can fault in it and need its fault map. Keep dead blocks' code and metadata until no thread can be there. 3.8, 4.9.
- Sources: general binary-translation design (no specific source)

**26. Deadlock between translation and invalidation.** If invalidation can be reached while the translation lock is already held on the same thread (for example because the translator's own memory changes pass through the same path as the guest's), a lock that is not recursive deadlocks. Make it recursive per thread, or keep the two paths apart.
- Sources: general design (no specific source)

**27. A thread killed while holding the translation lock.** `NtTerminateThread` on another thread ends it wherever it is, possibly inside the CPU DLL's C code with the lock held. Every other thread then waits forever. Keep the lock's critical sections short; this hazard exists for any lock in Windows code too.
- Sources: `dlls/ntdll/unix/thread.c` (`NtTerminateThread`), general Windows knowledge

**28. Writable and executable view mixed up.** Displacements written into code must be computed for the address it will run at, and written through the address that is writable. 6.3.
- Sources: follows from the two views of 6.3; OpenBSD `sys/uvm/uvm_mmap.c:177-197`

**29. Branch reach.** rel32 reaches ±2 GB. A cache above 4 GB may be out of range of the CPU DLL's helpers. 6.3.
- Sources: Intel SDM Vol. 2A CALL, JMP pages

**30. Code written through one address and run through another without serialization.** 6.3. Outside the manual's rules.
- Sources: Intel SDM Vol. 3A §14.6, §11.1.3

**31. Faulting inside the translator.** Reading guest code or guest data from C (decoding, helpers, CPUID filters that read guest memory) can fault. A fault there is a crash of the CPU DLL, not a guest exception, and it consumes guard pages. Check before reading, or read through an interface that cannot fault. 6.2.
- Sources: `dlls/ntdll/unix/virtual.c:4568-4578` (a guard page is reset on its first fault)

**32. Execute permission not checked.** Matters only while DEP is on, i.e. until a module without `NX_COMPAT` is loaded. 6.2.
- Sources: `dlls/ntdll/unix/process.c:76`, `dlls/ntdll/unix/virtual.c:239,282-285`, `dlls/ntdll/loader.c:1589-1594`

**33. Code changed without a notification.** Writable code pages (6.4) and other processes (6.5): a write into another process posts nothing, and a 64-bit actor posts nothing at all on x86-64.
- Sources: `dlls/wow64/virtual.c:929-941` (the `NtWriteVirtualMemory` thunk posts nothing), `dlls/kernelbase/memory.c:73-98` (poster compiled only for aarch64), `server/ptrace.c:409-413`, `:602-603`; Intel SDM Vol. 3A §11.1.3

**34. A full cache.** Long-running programs fill any fixed cache. Ending the process then is not an option; flush or reuse it (6.3).
- Sources: general binary-translation design (no specific source)

**35. Far transfers into 64-bit code ("Heaven's Gate").** Some 32-bit Windows programs and libraries switch to 64-bit mode with a far jump or call to the 64-bit code selector. 5.7.
- Sources: Intel SDM Vol. 2 JMP, CALL (far forms)

**36. Debugging translated code.** winedbg and Wine's backtraces show host frames in the code cache, which mean nothing to them. Build logging in from the start: per-fault logs with guest EIP and the guest frame chain, entries and exits, dropped blocks. A backtrace along the guest's EBP chain shows where guest code was. For hangs, list where every thread is (8.5).
- Sources: general debugging practice (no specific source)

## 7.4 OpenBSD

**37. Indirect branch tracking.** On CPUs with CET IBT, OpenBSD enforces ENDBR64 at every indirect branch target unless the program is marked `nobtcfi`. The Wine port is marked. A self-built loader must be too, or the translator must start every indirect target in the cache with ENDBR64. 6.8.
- Sources: OpenBSD `sys/arch/amd64/amd64/machdep.c:603-614`, `sys/kern/exec_elf.c:1074-1076`

**38. W^X.** 6.3.
- Sources: OpenBSD `sys/uvm/uvm_mmap.c:177-197`

**39. MAP_STACK.** Host RSP must always be on a MAP_STACK mapping. 6.6.
- Sources: OpenBSD `sys/arch/amd64/amd64/trap.c:656-660`

**40. libc owns `%fs`.** 6.7.
- Sources: OpenBSD `lib/libc/arch/amd64/SYS.h:64`

**41. The `fs32_sel` placeholder.** Without it, Wine's WoW64 setup on OpenBSD calls `ldt_alloc_entry` and exits with "No LDT support on this platform". This is the one Wine change the CPU DLL needs. 1.3.
- Sources: `dlls/ntdll/unix/signal_x86_64.c:2667-2669,2704-2716`; OpenBSD fork `81a0c6233f3`

**42. `gs:` in generated code.** On the OpenBSD fork a faulting `gs:` access in 64-bit code is emulated as an access to the 64-bit TEB, wherever the code is. A copied guest `gs:` operand, or translator code that reaches thread state through `gs:` (the usual x86-64 Windows way), therefore silently does something else, and slowly. 6.7.
- Sources: OpenBSD fork `dlls/ntdll/unix/signal_x86_64.c:2278-2284,2433-2440`, `include/winnt.h:2809-2815`

## 7.5 Threads and interrupts

**43. A thread suspended inside the translator.** A guest thread that suspends another thread of its process can stop it anywhere (4.8). Stopped while holding the translation lock, it blocks the suspending thread, which needs a translation before it reaches its resume call. Programs whose timer thread suspends the main thread run into this. A less obvious form: a thread stopped inside ntdll's wait-on-address code holds that queue's spin lock, so every thread that then waits or wakes on an address in the same queue spins at full speed, making no system calls. Listing every thread's native RIP and mapping it to Wine's modules shows where (8.5). The rule in 4.8 covers both forms; the choice of lock does not (3.8). A thread killed in the same stretch is pitfall 27.
- Sources: `dlls/ntdll/sync.c:844-848` (`spin_lock`), `:875-921` (`RtlWaitOnAddress`), `:969-1004` (`RtlWakeAddressSingle`), `dlls/ntdll/process.c:473-477`

**44. INT n copied into the code cache.** Copied unchanged, `int n` (n other than 3) is raised by the host from 64-bit code in the cache. Wine's handler then works on host state, and for the fast fail (0x29) it raises a noncontinuable last-chance exception at once, so the CPU DLL never gets to map it: the process ends with an unhandled `c0000409` at a code-cache address. C runtimes end a program with a fast fail on fatal errors, so any crashing program can hit this. Two vectors are worse, because code in the cache runs with the 64-bit code selector. Wine takes a copied `int 0x2e` for a native 64-bit system call, with the number from RAX (the guest's EAX) and a return address made for its own syscall stubs, and it skips `int 0x2d` with RAX 1, 3, 4 or 5 without raising anything. The CPU DLL never sees a last-chance exception because only a first-chance raise reaches the user-mode dispatcher, where wow64's hook runs. Follow 5.9.
- Sources: `dlls/ntdll/unix/signal_x86_64.c:1887-1941` (0x29 at :1894-1901, 0x2d with the 64-bit selector at :1905-1917, 0x2e at :1925-1935), `:1859-1879` (`handle_syscall_opcode`, return address at :1866), `dlls/ntdll/unix/thread.c:1716` (the user dispatcher only for a first chance); the fork has the same code

## 7.6 Code changes and single-stepping

**45. The cross-process work list runs full.** Wine's sender drops a notification when the target's list has no free entry and reports success anyway, so a flush item can be lost behind a burst of allocation or protection items. Check for an empty free list when draining, and flush everything then (6.5).
- Sources: `dlls/wow64/virtual.c:46-58`, `:61`, `dlls/wow64/syscall.c:958-986`, `dlls/ntdll/process.c:455-467`

**46. When the single-step trap comes.** Getting single-stepping roughly right is not enough for debuggers and for programs that use TF to detect them. The rules:
- The trap comes after the instruction that follows a POPF setting TF, not after the POPF.
- While stepping, a POPF that clears TF still traps after itself, because TF was set when it began; PUSHF pushes TF set.
- MOV SS and POP SS hold the trap back: no trap follows them, and the next instruction runs before the trap comes.
- The exception context has TF clear, so TF set by another thread with SetThreadContext gives exactly one trap unless the handler sets it again.
- A REP string instruction: the manual does not say whether a trap comes after each iteration or once. Check it on real 32-bit execution (a wow64cpu build, 8.5). If it is per iteration, EIP stays at the instruction until the last one, and running one iteration as the instruction without its prefix keeps the count right if that iteration faults.
- A thread suspended between a stepped instruction and its trap, and moved out of translated code for that (4.8), must still get the trap when it goes on. A test that steps through a long run of instructions while another thread keeps suspending and resuming the stepping one finds a lost trap quickly.
- Sources: Intel SDM Vol. 3B §20.3.1.4 (trap class, not after the instruction that sets TF, TF cleared for the handler, none after MOV SS or POP SS; :190587-190606 in the text), Vol. 3A §7.8.3 (the trap after MOV SS or POP SS is suppressed until the next instruction has run, :164255-164257), Vol. 2B REP page (a suspended repeat leaves EIP at the instruction and ECX after the last completed iteration, :91519-91523); `dlls/ntdll/unix/signal_x86_64.c:2380-2396` (TF cleared in the reported context, :2395), `dlls/wow64/syscall.c:1659-1662` (`Wow64RaiseException` clears TF for vector 1)
