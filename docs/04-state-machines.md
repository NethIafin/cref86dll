# 4. State machines

Each section gives the states, the events that move between them, and what must be true in each state. The tables describe behaviour, not code.

## 4.1 Process

| State | Entered when | What holds |
|---|---|---|
| Not loaded | process start | 64-bit ntdll runs. No 32-bit code has run. |
| Initialised | `BTCpuProcessInit` returns | Code cache, directory and locks exist. `CpuFlags` has `WOW64_CPUFLAGS_SOFTWARE`. The two entry addresses are reserved below 4 GB. |
| Published | wow64 writes the entry addresses into 32-bit ntdll (`__wine_syscall_dispatcher`, `__wine_unix_call_dispatcher`, `Wow64Transition`) | From now on any thread can arrive at an entry address. wow64 has read the guest `SegSs` it will compare against. |
| Running | the first thread enters `BTCpuSimulate` | All other machines below run. |
| Terminating | `BTCpuProcessTerm` (before, then after) | Write statistics and logs. Threads may still be inside translated code. Free nothing that a running thread could touch. |

Sources:
- `dlls/wow64/syscall.c:990-1072`, `dlls/wow64/process.c:1151-1153`

## 4.2 Thread

| State | Entered when | What holds |
|---|---|---|
| Created | Wine creates the thread | CPU area holds the initial 32-bit context (`Eip` = 32-bit `RtlUserThreadStart`, `Eax` = start address, `Ebx` = argument). |
| Thread-initialised | `thread_init` in wow64: `WOW32Reserved` = bop address, then `BTCpuThreadInit` | Per-thread state may exist. wow64 then rewrites the context to enter 32-bit `LdrInitializeThunk` with a copy of the start context on the guest stack. |
| Simulating (level 1) | `cpu_simulate` → `BTCpuSimulate` | 4.3 applies. Further levels can stack on top (4.6). |
| Exiting | the guest calls `NtTerminateThread` (a Wine call that does not return) | `BTCpuThreadTerm` may run. Per-thread state may be freed once the thread no longer runs. |

Sources:
- `dlls/ntdll/unix/signal_x86_64.c:2915-2935` (initial 32-bit context)
- `dlls/wow64/syscall.c:1077-1126` (`thread_init`), `:1492-1501`, `dlls/wow64/process.c:1166`

## 4.3 One simulation level

Each active `BTCpuSimulate` call is a level. A thread has one level normally, more while callbacks or APCs run.

| State | Guest state is in | Leaves to |
|---|---|---|
| **Entering** | CPU area | Loading: take the whole context from the CPU area into the per-thread registers and flags, restore the guest FP state if it was saved, clear `RESET_STATE`, → Dispatching with `Eip`. |
| **Translated** (guest code runs) | host registers, RFLAGS, FP hardware | → Translated (chained jump or indirect-table hit); → Dispatching (unlinked exit or table miss, with the target); → Helper (complex instruction); → Faulted (host exception) |
| **Dispatching** | per-thread state; guest FP saved | → Translated (target found or translated); → Wine call (target is an entry address, 4.5); → Raising (target unreadable or not executable, 4.7) |
| **Helper** | per-thread state; guest FP saved if the helper is C | → Translated (continue after the instruction); → Raising (the instruction raises) |
| **Wine call** | CPU area for integer/control state, hardware for FP | → Dispatching (normal return or context reset, 4.5); → a deeper level (callback, APC, 4.6); → nowhere (thread exit, `NtCallbackReturn`, APC `NtContinue`: the level is abandoned without returning) |
| **Faulted** | host registers at the fault | 64-bit exception dispatch → `BTCpuResetToConsistentState` → Exception (4.7) |
| **Exception** | CPU area | wow64 rewrites the CPU area to the guest's exception dispatcher and unwinds to `cpu_simulate`; this level ends, and `cpu_simulate` starts a fresh one → Entering |

Rules that follow:

- A level can end without returning: an unwind, a `longjmp`, or an `NtContinueEx` that discards its host frames. Nothing may depend on a level's cleanup code running. Per-level data lives in its own stack frame, or is reset at the next Entering.
- In Translated no C code runs, so no lock is held there and no FP state needs saving.

Sources:
- `dlls/wow64/syscall.c:1264-1286` (`cpu_simulate` and its handler), `:644-662` (`NtCallbackReturn` uses `longjmp`), `:676-701` (`NtContinueEx` with APC frames)
- `dlls/wow64cpu/cpu.c:279-296` (BTCpuSimulate loads the context and enters through the "return" path)

## 4.4 The dispatcher

The thread is in the dispatcher whenever translated code cannot continue by itself: at an unlinked exit, at an indirect-table miss, and on Entering. The dispatcher holds a guest address. It is the only place where the thread runs translator code at a clean guest instruction boundary without holding the translation lock. Rules it must keep:

- **Entry addresses are never translated.** The system call entry and the Unix call entry (2.5) always mean a Wine call (4.5). Nothing at those addresses may ever be translated, so recognising them must not depend on a cache lookup.
- **Only current translations are reachable.** Linked exits and indirect-table entries may point only at translations that are still current (4.9, 6.4). Links and the table only save time: dropping every link and emptying the table must never change what the guest computes.
- **Translation needs permission.** A block is built only from readable guest bytes on pages the guest may execute (6.2). Otherwise the guest gets an access violation for execution at the target, with the guest state of the branch that led there (Raising).
- **Work that needs a clean boundary belongs here**: draining the cross-process work list (2.4, 6.5), single-stepping (TF) if it is supported, and acting on requests that arrived while the thread was in translated code.

It leaves for a Wine call (an entry address), for Translated (a current translation found or built), or for Raising (unreadable or not executable).

Sources:
- `dlls/wow64/syscall.c:1567-1629`

## 4.5 A Wine call (system call or Unix call)

This is the contract between a translator and Wine when 32-bit ntdll reaches an entry address with the stack laid out as in 2.5. wow64cpu's two thunks are the reference implementation (sources).

**At the call:**

- The CPU area holds the guest's `Eip` (the return address at [ESP]) and `Esp` as it will be after the return: ESP + 4 for a system call, ESP + 20 for a Unix call. It also holds `Ebx`, `Ebp`, `Esi`, `Edi` and `EFlags` (wow64cpu stores `EFlags` only on its system call path). The segment values are unchanged. Wine reads the guest state from there.
- The guest's FP and vector state is in the hardware registers, where Wine reads it (2.2).
- A system call goes to `Wow64SystemServiceEx` with the number from EAX and a pointer to the arguments at ESP + 8. A Unix call goes to `__wine_unix_call_dispatcher` with the 64-bit handle at ESP + 4, the code at ESP + 12 and the argument pointer at ESP + 16.

**After the call:**

- The return value must be in the CPU area's `Eax` before `RESET_STATE` is examined. A suspend during the call sets `RESET_STATE` although it wrote the same context back. If the result is not in the CPU area by then, the guest continues with the old `Eax`, which is the system call number (pitfall 1).
- With `RESET_STATE` set: clear it, and resume from the whole CPU area context (every register, `Eip`, `Esp`, `EFlags`). Any write of the control registers sets it: `NtContinue`, `NtSetContextThread` on the thread itself, exception unwinding, a suspend during the call. `NtContinue` returns its context's `Eax`, so the stored result and the context agree.
- Without it: resume at the CPU area's `Eip` and `Esp`, with `Eax` = the result and `Ebx`, `Ebp`, `Esi`, `Edi` as the CPU area holds them. A context write of only the integer registers changes them without setting `RESET_STATE`; wow64cpu reloads these four from the context on every system call return. `Ecx` and `Edx` are undefined after the call (volatile in the 32-bit calling convention).
- The call may also never return (thread exit), or run a deeper level first (4.6).

Sources:
- `dlls/wow64cpu/cpu.c:181-198` (system call: state saved, call), `:200-212` (reload from the context, `RESET_STATE` check), `:214-232` (full-context path), `:249-273` (Unix call)
- `dlls/ntdll/unix/signal_x86_64.c:1266-1272` (`RESET_STATE` set when control registers are written), `:2588-2597` (set by a suspend inside a call)
- `dlls/wow64/syscall.c:180-190` (`get_context_return_value`), `:676-701` (`NtContinueEx` returns it)

## 4.6 Nested levels: user callbacks and APCs

Both start while a level is in its Wine call state.

**User callback** (for example a window procedure called from inside a `win32u` call):

1. wow64 saves the current 32-bit context and builds the callback frame on the guest stack. It points the CPU area at 32-bit `KiUserCallbackDispatcher`, then runs `cpu_simulate` under `setjmp`. That starts a new level.
2. The guest runs the callback. It finishes with `NtCallbackReturn`, a Wine call from the inner level.
3. `NtCallbackReturn` `longjmp`s straight back into the outer `Wow64KiUserCallbackDispatcher`. The inner level's host frames are dropped: no return and no unwind.
4. wow64 writes the saved context back and restores the CPU area's `Flags` to the value they had before the callback. Then it returns into the outer Wine call. The outer level continues as in 4.5.

**User APC** (delivered during an alertable wait):

1. Wine's 64-bit APC dispatcher calls `Wow64ApcRoutine`. It builds the 32-bit APC frame from the current CPU area context, points the CPU area at 32-bit `KiUserApcDispatcher`, and calls `cpu_simulate`. That starts a new level, which never returns.
2. The guest runs the APC and calls `NtContinue` with the saved context.
3. wow64's `NtContinueEx` writes that context into the CPU area (setting `RESET_STATE`), finds the APC frame and calls the 64-bit `NtContinueEx` with the 64-bit context saved when the APC was delivered. The inner level's host frames are dropped.
4. The outer Wine call returns, and the outer level sees `RESET_STATE` and continues from the CPU area.

What the CPU DLL must therefore support:

- `BTCpuSimulate` running again on the same thread, further down the same host stack, while an outer level waits.
- Levels that disappear without returning (4.3).
- The CPU area being the only carrier of guest state between levels. An outer level's guest registers must be in the CPU area before its Wine call, because the inner level overwrites the per-thread register copies.

Sources:
- `dlls/wow64/syscall.c:1396-1488` (`Wow64KiUserCallbackDispatcher`, flags restored at :1486), `:644-662`, `:1310-1386` (`Wow64ApcRoutine`), `:676-701`

## 4.7 Exceptions

**A host fault in translated code** (access violation, divide error, FP exception, invalid or privileged instruction):

1. OpenBSD delivers a signal. Wine's Unix handler first tries to resolve a page fault itself (guard pages, write watches, and on the OpenBSD fork its `%gs` emulation, 6.7); a fault it resolves is invisible to the CPU DLL. Otherwise it turns the signal into a 64-bit exception and starts 64-bit `KiUserExceptionDispatcher` on the thread's 64-bit stack.
2. `Wow64PrepareForException` → `BTCpuResetToConsistentState`. RIP is in the code cache, so the CPU DLL rebuilds the guest state at the faulting guest instruction (3.7) and writes it to the CPU area. It sets the record's exception address to the guest instruction (or the guest-visible code, e.g. a breakpoint), and rewrites the 64-bit context and machine frame to look as if the thread were inside `BTCpuSimulate`'s frame.
3. 64-bit dispatch walks the frames from that context with the unwind data. It reaches `cpu_simulate`, whose handler calls `Wow64PassExceptionToGuest`. That builds the 32-bit exception record and context on the guest stack, points the CPU area at 32-bit `KiUserExceptionDispatcher` (adjusting `Eip` for breakpoints, 2.3) and unwinds to the `cpu_simulate` loop.
4. A new level starts at Entering. The guest's SEH runs. A handler that continues execution calls `NtContinue`, a Wine call that ends with `RESET_STATE` (4.5).

**A guest exception the translator detects itself** (`int n`, `into` on overflow, `bound` out of range, an unreadable or non-executable target, `ud2` or an undefined opcode) has two routes:

- **Let a host instruction raise it** in translated code (for instance a host `ud2` standing for an invalid guest opcode, or a host `int3`), and fix the record up in `BTCpuResetToConsistentState`. `into` and `bound` can be raised this way, as a `ud2` with a fix-up and the exception code rewritten there.
- **Call `Wow64RaiseException`** from the dispatcher or a helper, with the CPU area current and `Eip` set as 2.4 describes. Only do that from C code reached through ordinary calls from `BTCpuSimulate`. The 64-bit unwinder must be able to walk from there to `cpu_simulate` (pitfall 7).

Sources:
- `dlls/wow64/syscall.c:1505-1562`, `:195-268`, `:1272-1286`, `:1632-1716`
- `dlls/ntdll/unix/virtual.c:4568-4578`; OpenBSD fork `dlls/ntdll/unix/signal_x86_64.c:2433-2440` (page faults: `virtual_handle_fault`, then `handle_gs_fault`)
- `dlls/wow64cpu/cpu.c:408-438`

## 4.8 Suspension and other threads' contexts

When another thread suspends thread T, Wine sends T a signal. What T then reports depends on where it was:

- **T is inside a Wine call.** Wine's handler reports T's 64-bit context and the CPU area, which is current (4.5). If the suspender writes T's 32-bit control registers, Wine sets `RESET_STATE` and T picks the new context up when its Wine call returns. This case needs no help from the CPU DLL.
- **T is in translated code, the dispatcher or a helper.** Wine's handler reports the 64-bit context of the host code and the CPU area as the 32-bit context. The CPU area still holds the state from T's last Wine call, so the reported `Eip` and registers are stale. If the suspender writes T's 32-bit context, Wine stores it in the CPU area but sets no flag. T resumes in its host code and never sees the change.

Effects: debuggers and profilers see wrong 32-bit positions. A program that suspends its own threads and redirects them with `SetThreadContext` will miss. Garbage-collecting runtimes that suspend threads to inspect them can be affected the same way.

What can be done:

1. Accept it at first. Only programs that inspect or redirect other threads notice.
2. Keep the CPU area's `Eip` at least roughly current, for example at block entries. This is costly, and it still cannot fix the registers.
3. Settle the thread from inside the CPU DLL, for the suspends the guest itself asks for. The guest's `NtSuspendThread` of another thread of its process passes through the CPU DLL's Wine-call path (4.5), where it can be recognised by its system call number. Wine's 32-bit and 64-bit system call tables give it the same number, and 64-bit ntdll's `NtSuspendThread` stub loads that number at a fixed offset, so it can be read there instead of hard-coded. What has to hold: once the suspend has taken effect, the thread's 32-bit context in the server is its exact guest state, and a context the suspender sets is the one the thread goes on with. Where the thread stopped decides how. In translated code, at a point the fault map describes exactly, its guest state follows from its native registers: write that as its 32-bit context and point its native RIP at a way back into the dispatcher that takes the state from the CPU area. Anywhere else in the CPU DLL (dispatcher, translator, the lock stretch below), let it run on to the next point where its whole guest state is in memory and it holds no lock, and stop it there with that state published. When it is resumed, it takes its state from the CPU area. In a Wine call nothing is needed. Limit: suspends from other processes and `NtSuspendProcess` do not pass through the guest's system call, so they still see the stale context.
4. A Wine change, so the suspend path can ask the CPU DLL to bring the CPU area up to date and to pick up a changed context, also for the cases option 3 cannot see. Wine has a related mechanism for ARM64EC emulators (a "doorbell" checked by `signal_set_full_context`). This is outside the BTCpu interface and would be a Wine design decision.

**Stopped inside the CPU DLL.** The same signal can stop T in the CPU DLL's own C code: in the translator with the translation lock held, or in ntdll's wait and wake code for that lock. wow64 gives the CPU DLL no say: `RtlWow64SuspendThread` and wow64's `NtSuspendThread` thunk both make the plain system call (Wine marks the first with a FIXME about `Wow64SuspendLocalThread`). A program that suspends its own threads, such as a game whose timer thread suspends the main thread, then deadlocks: the suspending thread needs a translation before it reaches its resume call (pitfall 43).

What has to hold: a suspend the guest asks for never leaves a thread stopped between starting to take the lock and having given it back, and the guest still sees the suspend counts of a plain `NtSuspendThread`. What Wine offers for that:

- A context query of a suspended thread returns only after the thread has really stopped. The server answers "pending" until the thread has sent its context, and ntdll waits for it.
- `ThreadBasicInformation` gives a 64-bit caller the thread's 64-bit TEB, so a flag kept there is visible to other threads. 32-bit callers get the 32-bit TEB, 0x2000 further on.
- Suspend and resume return the previous count, so a thread that someone else has suspended as well can be recognised and left where it is.

Such a flag can mark the lock stretch. When the guest suspends a thread of its own process that stopped inside the stretch, let that thread go on to the next stopping point of option 3 and stop it there. Letting it run on briefly and suspending it again until it stops outside the stretch also works, but every retry costs another suspend and context query.

Sources:
- `dlls/ntdll/unix/signal_x86_64.c:2545-2612` (`usr1_handler`: inside-syscall branch :2554-2599 sets `RESET_STATE`; other branch :2600-2609 does not)
- `dlls/ntdll/unix/thread.c:1094-1131` (the 32-bit context reported and taken back is the CPU area)
- `dlls/ntdll/unix/signal_arm64.c:408-424` (`signal_set_full_context` checks `SuspendDoorbell` for ARM64EC), `dlls/ntdll/signal_arm64ec.c:102-105`
- `dlls/ntdll/process.c:234-237` (`RtlWow64SetThreadContext`)
- `dlls/ntdll/ntsyscalls.h:256`, `:529` (`NtSuspendThread` is 0xfc in the 32-bit and the 64-bit table), `include/wine/asm.h:293-295` (the x86-64 stub: the number follows the `movl` opcode at offset 3)
- `dlls/ntdll/process.c:473-477` (`RtlWow64SuspendThread` with the FIXME), `dlls/wow64/process.c:1132-1138` (`wow64_NtSuspendThread`), `:748-749` (32-bit callers get the 32-bit TEB)
- `server/thread.c:919-939` (`stop_thread`, `suspend_thread`: a pending context and SIGUSR1), `:2192-2279` (`get_thread_context` answers pending until the thread has sent its context)
- `dlls/ntdll/unix/thread.c:1947-2000` (ntdll's `get_thread_context` waits while the answer is pending, :1969-1973), `:2225-2252` (`ThreadBasicInformation`: the TEB is changed only for old-style WoW64)

## 4.9 Block life

| State | Meaning | Next |
|---|---|---|
| Absent | no translation for this guest address | → Live (translated on first arrival) |
| Live | in the directory and indirect table; exits may chain into it | → Live (more exits chained in); → Dead (invalidated) |
| Dead | removed from the directory and the indirect table; every exit chained into it points back to its dispatcher path | → Reclaimed (cache flush, when no thread can be inside, 3.8) |
| Reclaimed | its cache space and metadata may be reused | |

A Dead block's code and fault map stay valid. A thread already inside it finishes the block normally and then leaves through an exit that now goes to the dispatcher. If it faults there, the fault must still map back.

Sources:
- general binary-translation design (no specific source); the events that kill blocks: 2.7, 6.4, 6.5

## 4.10 Guest page life (for invalidation)

| State | Meaning | Event | Next |
|---|---|---|---|
| No code | no live block was read from this page | translation reads it | Has code |
| Has code | at least one live block was read from it | free, unmap, protect change, flush, or a write detected (6.4) | No code: every block that read the page goes Dead |

A cheap summary (for example one bit per large region) lets the common case, a notification about memory that never held translated code, return without taking the lock.

Sources:
- `dlls/wow64/virtual.c` (the notifications, lines listed in 2.1); general design (no specific source)
