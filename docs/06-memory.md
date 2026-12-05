# 6. Memory

## 6.1 One address space, identity-mapped

Guest addresses are host addresses. A 32-bit pointer in guest code, zero-extended, is the address of the same byte for the 64-bit translator. Nothing is copied or remapped. That is what Wine's WoW64 design already assumes: wow64.dll passes 32-bit pointers on to 64-bit functions after widening them.

- **The guest's range.** Wine places everything a 32-bit program can see below 4 GB: its images, heaps, stacks, the 32-bit TEB and PEB. A program marked large-address-aware gets almost all of the low 4 GB (Wine blocks the top 128 KB). Any other program gets the low 2 GB (Wine blocks the 64 KB just below 2 GB).
- **The guest cannot leave its range** if every guest memory operand is computed with 32-bit address arithmetic (5.4). That is also what protects the translator's own memory.
- **The translator's memory goes above 4 GB:** the code cache, its metadata, the per-thread state and any C heap the CPU DLL uses. Ask for it explicitly with an address requirement (`NtAllocateVirtualMemoryEx` or `NtMapViewOfSectionEx` with `MEM_ADDRESS_REQUIREMENTS`, lowest address 4 GB). Don't rely on where an allocation without requirements lands. Memory below 4 GB is the guest's, and a large-address-aware program may need all of it.

Sources:
- `dlls/ntdll/unix/virtual.c:3889-3900` (`user_space_wow_limit`: 4 GB - 1 with `IMAGE_FILE_LARGE_ADDRESS_AWARE`, else 2 GB - 1; the blocked areas)
- `dlls/ntdll/unix/thread.c:1203-1220` (the 64-bit stack of a WoW64 thread is placed above 4 GB)
- `include/winnt.h` (`MEM_ADDRESS_REQUIREMENTS`), `dlls/ntdll/ntdll.spec` (`NtAllocateVirtualMemoryEx`, `NtMapViewOfSectionEx`)

## 6.2 Reading guest code

The translator reads guest instructions with ordinary loads. Two things follow.

**It must not fault.** A fault inside the CPU DLL's own C code is a crash, not a guest exception (3.7). Before reading guest bytes, ask Wine for the protection of the pages involved (`NtQueryVirtualMemory`, cached per page if that is too slow), and treat these as unreadable:

- uncommitted pages;
- `PAGE_NOACCESS`;
- **guard pages.** Reading one in the translator would consume its one-shot guard exception. Leave the read to the guest, so the guard exception is raised at the right guest instruction.

A block that would need an unreadable byte ends before that instruction. If the very first instruction is unreadable, the guest gets an access violation for execution at that address, with the guest state at the branch that led there. An instruction can cross a page boundary, so check both pages.

**It decides on execute permission itself.** On hardware, running code from a page without execute permission raises an access violation with the "execute" flag (8 in `ExceptionInformation[0]`). The translator only reads guest pages, so the hardware never checks. Follow the guest page's protection: if no `PAGE_EXECUTE*` bit is set, raise the execute fault, unless the process has switched data execution prevention off (`ProcessExecuteFlags` with `MEM_EXECUTE_OPTION_ENABLE`; `BTCpuNotifyProcessExecuteFlagsChange` reports changes). Wine's own default for a process is `MEM_EXECUTE_OPTION_DISABLE`, i.e. DEP on. But Wine's loader switches the whole process to `MEM_EXECUTE_OPTION_ENABLE` as soon as it loads any module (the program or a DLL) whose header lacks the `NX_COMPAT` flag, which old programs and their DLLs usually lack. From then on Wine makes every readable page below 4 GB executable ("forced exec"), so wow64cpu would run code from any readable guest page, and so should the translator. The execute check therefore matters only in processes where every loaded module is `NX_COMPAT`. The change reaches the CPU DLL through `BTCpuNotifyProcessExecuteFlagsChange`, also when the loader makes it.

Wine maps every executable guest page readable on the host. So OpenBSD's execute-only mappings (6.8) never stop the translator from reading guest code.

A translator that checks only readability treats every readable page as executable. That matches Wine once DEP is off, and is more permissive than wow64cpu while DEP is still on.

Sources:
- `dlls/ntdll/unix/virtual.c:1175-1188` (`get_unix_prot`: VPROT_EXEC adds PROT_READ), `:239`, `:284`, `:4954-4970` (forced exec when DEP is off)
- `dlls/ntdll/unix/process.c:76` (default `execute_flags`), `:1766-1785` (`ProcessExecuteFlags`), `include/winternl.h:2019-2022`
- `dlls/ntdll/loader.c:1589-1594` (a module without `IMAGE_DLLCHARACTERISTICS_NX_COMPAT` switches the process to `MEM_EXECUTE_OPTION_ENABLE`), `dlls/ntdll/unix/virtual.c:282-285` (`needs_force_exec`: below 4 GB only), `dlls/wow64/process.c:950-954` (the thunk passes the change to `BTCpuNotifyProcessExecuteFlagsChange`)
- `dlls/wow64/process.c:952-953` (`BTCpuNotifyProcessExecuteFlagsChange`)

## 6.3 The code cache under W^X

OpenBSD refuses a mapping that is writable and executable at once unless the program is marked `wxneeded` and runs from a file system mounted `wxallowed`. Without both, `mmap`/`mprotect` with write and execute fails with ENOTSUP (or kills the process with `kern.wxabort`). The check is per mapping. Two mappings of the same memory, one writable and one executable, are allowed.

So the cache is one shared memory object (a pagefile-backed section from `NtCreateSection`) mapped twice:

- a read-write view, which the emitter writes through;
- a read-execute view, which threads execute from.

The two views are at different addresses, so every location has two addresses: one to write, one to run. Branch displacements and chained jumps must be computed for the executable view, and written through the writable one.

This works the same whether the Wine build is `wxneeded` or not. The OpenBSD port of Wine 11.23 dropped `wxneeded`, so a translator for the port must not need a writable and executable mapping. Besides the dual view, the other way is to flip cache pages between read-write and read-execute around each write, as Wine's own W^X workarounds do for application code. That costs a protection change per write, and other threads that run from the page fault while it is writable.

**Ordering rules from the manual:**

- **Same thread.** Writing code through one linear address and running it through another counts as a debugger-style modification. The manual asks for a serializing instruction (such as CPUID) between the write and the first execution. Doing that once after each batch of new blocks, on the thread that wrote them, before it jumps there, is enough.
- **Other threads.** Another thread running newly written or patched code is cross-modifying code. The manual's protocol has the writer publish a flag after the code, and the executing thread see the flag and then serialize before running the code. A new block only becomes reachable through the directory, the indirect-branch table or a patched jump. A thread that reaches it through the dispatcher (C code) can serialize there.
- **Patched jumps are the hard case.** Patching a chained jump with one aligned 4-byte atomic store of its displacement, without serializing, lets a thread see either the old or the new target, but it is outside the manual's protocol. Treat it as a known risk if you do it.

**Reach.** A host `call rel32` or `jmp rel32` reaches ±2 GB. The cache, above 4 GB, may be further than that from the CPU DLL's own code (64-bit DLLs in a Wine process often sit at high addresses). Either reserve the cache near the DLL, or reach the helpers through an absolute address in a register or a memory slot.

**Full cache.** Reserve a large range and commit as it grows. When it is full, old translations have to go while threads may still be running in them. Flushing everything once all threads are outside translated code works, but getting every thread out at once is the hard part: threads waiting in Wine calls are outside already, the others have to be brought to the dispatcher. One way to avoid the "at once": split the cache into a few regions, of which only the newest holds live blocks. When that one is full, all its blocks are dropped together: they leave the directory and the indirect-branch table, and since no live block is in another region, no live link points into them. Translation then moves on to an older region that no thread can still be in, and reuses its space. Each thread records the one region it may be running in (the one the dispatcher last sent it into, none during a Wine call), which is enough to tell when a region is free. A suspended thread keeps its region until it runs again, unless it is moved out (4.8, option 3). Test it with a small cache while threads keep generating new code and another thread suspends them and reads and sets their contexts.

Sources:
- OpenBSD `sys/uvm/uvm_mmap.c:177-197` (`uvm_wxcheck`: ENOTSUP or abort, unless wxneeded on a wxallowed mount; per mapping)
- `dlls/ntdll/unix/virtual.c:240` (`write_exec_disallowed`)
- OpenBSD fork commit `51aac85afe2` (Wine also detects W^X through ENOTSUP)
- Intel SDM Vol. 3A §14.6 (modifying code through a different linear address needs a serializing operation), §11.1.3 (self- and cross-modifying code protocols)
- the OpenBSD port `emulators/wine`, update to 11.23 (`USE_WXNEEDED` removed from the port Makefile)

## 6.4 Finding changed guest code

A translation stays valid only while the guest bytes it came from stay the same. The guest changes code in three ways, and they need different answers.

**1. The memory goes away or is replaced** (a DLL unloaded and another loaded at the same address, a JIT buffer freed and reused). wow64 tells the CPU DLL about every such call made by this process (2.6): free, unmap, map, protection change, flush, a file read into memory. Drop every live block that read bytes from the range (4.9, 4.10).

- For an unmap, wow64 passes only the base address. Find the view's extent in the "before" call, while it still exists: ask `NtQueryVirtualMemory` region by region while the regions belong to the same allocation (same `AllocationBase`).
- Dropping in the "before" call is safe even if the call then fails: the next arrival just translates again.
- This happens in ordinary use: a DLL is unloaded and another one is mapped at the same address. Translations kept from the old one would go on running the old code.

**2. The program says it changed code**: `NtFlushInstructionCache`, or a protection change around the write (unprotect, write, protect back). That arrives through the same notifications.

**3. The program writes code into memory that stays writable and executable, without telling anyone.** No notification arrives. Known approaches:

- **Write-protect guest pages that have translations.** A later guest store faults, and the CPU DLL can then drop the page's blocks, give write access back and repeat the store. The fault reaches the CPU DLL through `BTCpuResetToConsistentState`. To repeat the store instead of giving the guest an exception, leave the context untouched there and handle the fault in a 64-bit vectored exception handler: Wine's 64-bit `KiUserExceptionDispatcher` calls `Wow64PrepareForException` first, then the vectored handlers. Problems to solve: guest code that queries the page sees the translator's protection instead of its own, the guest's own protection changes have to be merged, and Wine's write-watch support uses page protection too. The main obstacle under Wine is that Wine refuses writes into such a page itself. A system call that reads data into a guest buffer on a page made read-only through Wine fails with an error instead of faulting where the CPU DLL could step in, because Wine retries such a read only for write-watch pages.
- **Check the bytes.** For blocks translated from writable pages, keep a copy or hash of the guest bytes and compare at block entry. Simple, but it costs on every entry of such a block. The check must leave the guest's flags and registers as they were, also on the path that finds a change, and a changed block must be dropped and translated again before any of its code runs. A store into a later instruction of the block that is running is seen only at the block's next entry. The SDM gives self-modifying code two ways to be safe on every processor: a jump after the store, or a serializing instruction such as CPUID. A block-entry check covers both only if blocks end at every jump and after every serializing instruction the guest can run. A translator that ends blocks at jumps but runs CPUID inside a block misses the second way within one block. Programs written for older processors may use neither, since the Pentium and P6 family detect a store into an instruction they have already fetched; such a store into the running block is missed until its next entry.
- **Do nothing**, and accept that self-modifying code that never flushes runs stale.

Sources:
- `dlls/wow64/virtual.c:162-168,207-213,277,328-334,455-456,563-569,854-875`, `dlls/wow64/file.c:680-683`
- `dlls/ntdll/signal_x86_64.c:405-445` (x86-64 `KiUserExceptionDispatcher`: `Wow64PrepareForException` at :433, then `dispatch_exception` at :441)
- `dlls/ntdll/unix/virtual.c:4677-4693` (`check_write_access`: a page without write access fails unless it is a write-watch page), `:4725-4744` (`virtual_locked_read` retries a failed read only after that check)
- Intel SDM Vol. 3A §11.1.3 (the two options, :169761-169773 in the text), §14.6 (Pentium and P6 detect stores into prefetched instructions)

## 6.5 Changes made by other processes

Another process can write into this one's memory (`NtWriteVirtualMemory`: debuggers setting breakpoints, injectors, trainers) or change its protections. What reaches this process's CPU DLL depends on who does it:

- wow64 has a cross-process work list for this. It exists only with `WOW64_CPUFLAGS_SOFTWARE`, and the CPU DLL drains it with `Wow64ProcessPendingCrossProcessItems`, which hands each item to the matching `Notify*` or `Flush*` export.
- **A 32-bit process as the actor** posts items. Its own wow64 thunks for `NtAllocateVirtualMemory(Ex)`, `NtFreeVirtualMemory` and `NtProtectVirtualMemory` post a pre and a post item when the target is another process, and `NtFlushInstructionCache` posts a flush item. A 32-bit debugger that writes a breakpoint and then flushes the instruction cache, as debuggers do, therefore reaches the target's CPU DLL through the flush item.
- **The write itself posts nothing.** The `NtWriteVirtualMemory` thunk does not post, and nothing in Wine 11.23 posts the memory-write or heavy-flush items (`CrossProcessMemoryWrite`, `CrossProcessFlushCacheHeavy`); only Wine's tests use them.
- **A 64-bit process as the actor** posts nothing on x86-64: kernelbase's poster is compiled only for aarch64, and 64-bit ntdll does not post.
- On OpenBSD, Wine writes into another process through `ptrace`, which ignores page protection, so write-protecting translated pages does not catch these writes either.

- **A full list loses items silently.** The list is one 16 KB section: a 48-byte header and room for 408 entries of 40 bytes. Each allocation, free or protection change from another process posts two. When the free list is empty the sender posts nothing and still reports success. Wine has a function that sets the list's flush flag instead, and the drain turns that flag into a heavy flush of everything, but nothing in Wine calls it. A CPU DLL can notice afterwards: if the free list is empty when it drains, items may have been lost, so it should flush everything. About 200 protection changes on another page of a process whose threads make no Wine call in that time are enough to crowd out a flush item that comes after them.

So translations go stale silently when a 64-bit process patches code, or when any process patches code without flushing afterwards (unless the page is writable and the byte check of 6.4 catches it). Draining the work list after every Wine call and when a simulation level starts costs little and covers the flush case. The rest needs a Wine change that posts write notifications on x86-64 hosts too, or acceptance of the gap. Calling the flush-flag function from the sender when the free list is empty would close the full-list gap on Wine's side.

Sources:
- `dlls/wow64/syscall.c:1058` (work list created with `WOW64_CPUFLAGS_SOFTWARE`), `:1567-1629` (draining; item kinds mapped to `BTCpuNotifyMemoryAlloc/Free/Protect`, `BTCpuFlushInstructionCache2`, `BTCpuFlushInstructionCacheHeavy`, `BTCpuNotifyMemoryDirty`)
- `dlls/wow64/virtual.c:34-62` (posting into another process's list), `:160-166`, `:205-211` (allocation), `:326-332` (free), `:561-567` (protect), `:279` (flush), `:929-941` (`wow64_NtWriteVirtualMemory`: no post)
- `dlls/ntdll/process.c:318-346` (`RtlOpenCrossProcessEmulatorWorkConnection`: a list exists only for a WoW64 target with a work-list section, or an ARM64EC target)
- `dlls/kernelbase/memory.c:54-60`, `:73-98` (connection and poster compiled only for aarch64), `:136-146` (`FlushInstructionCache`, the only kernelbase poster)
- `include/winternl.h:337-345` (item kinds)
- `server/ptrace.c:409-413` (no `process_vm_writev`: the fast path returns -1), `:602-603` (fallback to `write_process_memory_ptrace`, :507)
- `include/winternl.h:308-333` (entry and list layout), `dlls/wow64/syscall.c:958-986` (a 16 KB section, :960; every entry that fits goes on the free list, :980-981), `dlls/wow64/virtual.c:46-58` (no free entry: nothing posted), `:61` (success all the same)
- `dlls/ntdll/process.c:455-467` (`RtlWow64RequestCrossProcessHeavyFlush`: sets the flush flag; in Wine 11.23 only `dlls/ntdll/tests/wow64.c` calls it), `dlls/wow64/syscall.c:1577-1587` (the drain: flush flag → `BTCpuFlushInstructionCacheHeavy(NULL, 0)`)
- OpenBSD `sys/kern/sys_process.c:933` (ptrace I/O uses `UVM_IO_FIXPROT`, which overrides page protection)

## 6.6 Stacks

There are two stacks per thread, and they never mix:

- **The guest stack** is the 32-bit stack Wine allocated for the thread, below 4 GB. Translated code reaches it only through memory operands based on the register that holds guest ESP. When the guest touches a stack guard page, the fault is handled inside Wine's signal handler before any exception is raised. Wine checks the faulting page against the 32-bit TEB's stack limits and grows the stack, so translated code needs nothing special. Running out of 32-bit stack becomes a normal stack-overflow exception.
- **The host stack** is the thread's 64-bit Wine stack, above 4 GB, mapped with MAP_STACK. Host RSP always points into it: translated code, the dispatcher, helpers, Wine calls and signal frames all use it.

This split matters on OpenBSD. On every page fault and system call the kernel checks that the user's stack pointer lies in a MAP_STACK mapping, and kills the access otherwise. On the OpenBSD fork the guest stacks Wine allocates are MAP_STACK too, but stacks a program carves out of ordinary memory are not, and translated code would then fault on them as soon as RSP pointed there. Keeping host RSP on the host stack avoids the question.

Host stack depth grows with nesting: every callback and APC level (4.6) runs `BTCpuSimulate` further down the same 64-bit stack. Keep each level's use of the host stack small.

Sources:
- `dlls/ntdll/unix/virtual.c:4489-4538` (`is_inside_thread_stack` and `grow_thread_stack` know the 32-bit stack from the WoW64 TEB), `:4568-4578` (guard page faults handled in `virtual_handle_fault`)
- OpenBSD `sys/arch/amd64/amd64/trap.c:656-660` (the MAP_STACK check on page faults)
- OpenBSD fork `dlls/ntdll/unix/virtual.c:3996-4021` (`set_stack_mapping`), `:4428` (`virtual_alloc_thread_stack` remaps every stack it allocates with MAP_STACK), fork `dlls/ntdll/unix/thread.c:1230` (the 32-bit guest stack is allocated through it too)

## 6.7 The 32-bit TEB and `fs:`

- **Address.** Each thread's 32-bit TEB is at the 64-bit TEB plus its `WowTebOffset` field. That is the FS base for the thread's whole life. Read it once per thread.
- **Contents.** Guest code changes its TEB directly through `fs:` (`ExceptionList`, `LastErrorValue`, TLS slots), and wow64 changes it too (for example the exception list around callbacks). Cache only the address, never TEB contents.
- **The FS selector** in the CPU area is Wine's value, a placeholder on OpenBSD (1.3). Report it when the guest reads FS (5.7). It never reaches the host's FS register.
- **Never touch the host's FS.** On OpenBSD the host FS base is libc's thread control block. Writing it (a copied `mov fs`, WRFSBASE, or a far transfer loading FS) breaks errno and thread-local storage for every C function on that thread.
- **Never use `gs:` in generated code.** OpenBSD cannot point GS at the 64-bit TEB. The fork therefore keeps the 64-bit TEB pointer in a slot of libc's TCB (`%fs:-0x20`); PE code built in the fork's tree gets an `NtCurrentTeb` that reads it there. A page fault in 64-bit code that is not an execute fault and that Wine's own fault handling does not resolve goes to the fork's `%gs` emulation, which treats the instruction at RIP as an access to the 64-bit TEB. That includes code in the translator's cache. A guest `gs:` operand copied into the cache would thus be emulated as a 64-bit TEB access, slowly and wrongly. Drop guest `gs:` (5.3) and keep the per-thread pointer in a register.

Sources:
- `include/winternl.h:637` (`WowTebOffset` in the 64-bit TEB), `dlls/wow64/wow64_private.h:75-78` (`NtCurrentTeb32`: the 64-bit TEB plus `WowTebOffset`), `dlls/wow64/syscall.c:1483` (wow64 writes the 32-bit exception list)
- OpenBSD `lib/libc/arch/amd64/SYS.h:64`, `sys/arch/amd64/include/tcb.h:25-28,50`
- OpenBSD fork: `include/winnt.h:2774-2776,2809-2815` (64-bit TEB at `%fs:-0x20`), `configure.ac:627` (`-D__WINE_OPENBSD_GS_REPLACE` for PE code), `dlls/ntdll/unix/signal_x86_64.c:2278-2284,2433-2440` (`handle_gs_fault` on page faults in 64-bit code)

## 6.8 OpenBSD protections that touch a translator

| Protection | Effect on the translator | What to do |
|---|---|---|
| W^X (`uvm_wxcheck`) | no writable-and-executable mapping without `wxneeded` + `wxallowed` | dual-mapped cache (6.3) |
| MAP_STACK check | RSP must be in a MAP_STACK mapping at every fault and system call | host RSP stays on Wine's 64-bit stack (6.6) |
| System call pinning (`pin_check`) | a `syscall` instruction outside libc's registered locations kills the process | never emit or copy SYSCALL/SYSENTER (5.10) |
| Execute-only memory through PKU (key 1) | PROT_EXEC-only pages are unreadable where the CPU has PKU; a guest WRPKRU could change that | Wine maps executable guest pages readable anyway (6.2); never copy WRPKRU, hide PKU (5.8) |
| Indirect branch tracking (CET IBT) | on CPUs with IBT, every indirect jump or call must land on ENDBR64, unless the program carries `PT_OPENBSD_NOBTCFI` | the Wine port sets `USE_NOBTCFI`, so Wine runs without IBT. A loader built some other way needs `-z nobtcfi`, or every indirect target in the cache needs ENDBR64. |
| UMIP | SGDT/SIDT/SLDT/SMSW/STR raise #GP where the CPU has UMIP | emulate them (5.7) |
| `%fs` = libc TCB | see 6.7 | |
| no settable `%gs` base | the fork emulates faulting `gs:` accesses in 64-bit code as 64-bit TEB accesses | never emit or copy `gs:` (6.7) |

Sources:
- OpenBSD `sys/uvm/uvm_mmap.c:177-197`, `sys/arch/amd64/amd64/trap.c:656-660`, `sys/sys/syscall_mi.h:55-112`
- OpenBSD `sys/arch/amd64/amd64/pmap.c:239-240,687-708` (execute-only through PKU)
- OpenBSD `sys/arch/amd64/amd64/machdep.c:603-614` (`maybe_enable_user_cet`: IBT on unless `PSI_NOBTCFI`), `sys/kern/exec_elf.c:1074-1076`, `sys/kern/kern_exec.c:629-631`, `sys/sys/exec_elf.h:482`
- the port diff `wine-11.23-sndio-wxorx.diff` (`USE_NOBTCFI = Yes` in the context of the port Makefile)
- OpenBSD `sys/arch/amd64/amd64/cpu.c:806-807` (UMIP)
