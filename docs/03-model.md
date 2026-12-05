# 3. Model and structure

This chapter describes the parts a translating CPU DLL needs and the rules that tie them together. It gives no algorithm. Where it names a choice, other choices can work too.

## 3.1 Components

| Component | Job |
|---|---|
| Decoder | Reads guest bytes at a guest address and returns one instruction: prefixes, opcode map, ModRM/SIB, displacement, immediate, length, and its conversion class (chapter 5). Must never fault on unreadable guest memory (6.2). |
| Translator | Turns a run of decoded guest instructions (a block, 3.4) into host instructions, following the class rules of chapter 5, and records the metadata the fault mapper needs. |
| Emitter | Writes host instruction bytes into the code cache's writable view. |
| Code cache | Holds translated code. On OpenBSD with W^X it is one memory object with a writable view and a separate executable view (6.3). |
| Block directory | Finds the translation for a guest address. It also indexes blocks by the guest pages they were read from, so invalidation can find them (6.4). |
| Dispatcher | Entered whenever translated code reaches a guest address with no direct link: looks the address up, translates on a miss, links the exit, and recognises the special targets (the two entry addresses from 2.5). |
| Wine bridge | Turns an arrival at a special target into a call of `Wow64SystemServiceEx` or the Unix call dispatcher, with the CPU area synchronised before and after (4.5). |
| Fault mapper | Given a host context in translated code, finds the guest instruction and rebuilds the guest state at it (3.7). Used by `BTCpuResetToConsistentState`. |
| Invalidation | Reacts to the memory notifications (2.6) by removing translations of changed guest memory and unlinking jumps into them. |
| Helpers | Ordinary C functions for guest instructions too complex to expand inline (BCD adjust, segment register loads, rare system instructions). Called from translated code with the guest state saved. |
| Per-thread state | Guest registers while the thread is outside translated code, the nesting levels of `BTCpuSimulate` (4.6), scratch space, a save area for the guest's x87/SSE/AVX state while C code runs. |

Sources:
- Wine interface: chapter 2

## 3.2 Where the guest state lives

The guest state is in exactly one place at any moment. Most bugs of this kind of program come from two copies drifting apart.

- **While translated code runs:** the guest general registers are in host registers (3.3), the arithmetic flags and DF are in the host RFLAGS, the x87/MMX/SSE/AVX state is in the hardware registers, and EIP is implied by which host instruction is running.
- **While the dispatcher or a helper runs:** the guest registers and flags are in the per-thread state. The guest's vector and x87 state must be saved before any compiled C code runs, and restored before translated code continues. Compiled C uses SSE registers freely (copies, zeroing), and could also find the guest's rounding mode, exception masks or a full x87 stack.
- **While Wine runs (a system call, a Unix call, a callback, an exception):** the guest's integer and control state is in the CPU area. The FP state is in the hardware registers, which Wine's syscall frame saves and restores around its own work. wow64cpu works the same way: it never saves FP state itself when it calls Wine.

That gives the **synchronisation rule** used throughout this document. Before any call into wow64 or Wine, write the guest's integer and control state to the CPU area and restore the guest's FP state into the hardware. After the call, take the integer and control state back from the CPU area, never from a private copy. Wine may have changed it.

Sources:
- `dlls/ntdll/unix/signal_x86_64.c:1212-1316` (FP through the syscall frame's `xsave`, registers through the CPU area)
- `dlls/wow64cpu/cpu.c:173-233` (no FP save around `Wow64SystemServiceEx`; registers reloaded from the context after the call, :200-212)

## 3.3 Register model

One mapping:

| Guest | Host |
|---|---|
| EAX, ECX, EDX, EBX, EBP, ESI, EDI | RAX, RCX, RDX, RBX, RBP, RSI, RDI (the guest value in the low 32 bits) |
| ESP | a high register (R12) |
| base of the 32-bit TEB, for `fs:` | a high register (R14) |
| pointer to the per-thread state | a high register (R15) |
| scratch for expansions | the remaining high registers |
| - | RSP stays the host stack: the thread's 64-bit Wine stack, above 4 GB |

Why this shape:

- A copied instruction keeps its register encoding, apart from ESP, so most instructions need no register rewriting.
- A 32-bit operation zero-extends its result into the full 64-bit host register. So the upper halves of the mapped registers stay zero without extra work, and a mapped register can serve directly as a 64-bit base for 32-bit-sized addresses. 8- and 16-bit operations leave the upper bits alone, so this holds as long as the upper halves start out zero.
- The guest stack is never the host stack. Host calls, signal frames and Wine's exception handling never write onto the guest stack, and the guest stack needs no MAP_STACK (6.5).

The price is that every instruction naming ESP must be re-encoded with a REX prefix. A REX prefix changes the meaning of the byte registers AH, CH, DH and BH into SPL, BPL, SIL and DIL. An instruction that uses ESP and one of AH..BH at once therefore cannot be expressed directly (pitfall 13).

The alternative, guest ESP in RSP as wow64cpu does in hardware, saves little. PUSH and POP still have to be rewritten, because 64-bit mode has no 32-bit push (chapter 5). And it puts every host-side push, call and signal frame onto the guest stack.

Calls from translated code into C helpers follow the Windows x64 calling convention, because the CPU DLL is a 64-bit PE DLL:

- arguments in RCX, RDX, R8, R9;
- RAX, RCX, RDX and R8-R11 are volatile, so guest EAX, ECX and EDX must be saved around a helper call;
- RBX, RBP, RSI, RDI, R12-R15 and XMM6-XMM15 are preserved by the callee;
- 32 bytes of shadow space, and a 16-byte aligned stack at the call.

Sources:
- Intel SDM Vol. 1 §3.4.1.1 (32-bit results zero-extended; 8/16-bit results leave upper bits; AH..DH not addressable with REX)
- Intel SDM Vol. 2A §2.2.1.2 (REX fields)
- Windows x64 calling convention: public knowledge; Wine's own x86-64 assembly follows it, e.g. `dlls/wow64/syscall.c:1266-1270` (`subq $0x28,%rsp` before a call)

## 3.4 Blocks

The unit of translation is a block: guest instructions from one entry address up to and including the first instruction that ends it. A block ends:

- at any control transfer (branches, calls, returns, loops, far transfers);
- at instructions that need the dispatcher or raise an exception (`int`, `int3`, `into`, `hlt`, invalid opcodes, privileged instructions if they are not copied);
- at a length limit, so a long straight run cannot hold the translation lock for long (for example 128 instructions);
- where the next bytes cannot be read (6.2).

A block records:

- the guest start address and the guest byte ranges it was read from (possibly two pages);
- its exits and their targets;
- for every guest instruction, the host code range it became, so faults can be mapped back (3.7).

A guest address can be the start of more than one block, for example after an invalidation. Only the current one is reachable through the directory. An older one may still be running in another thread.

Sources:
- general binary-translation design (no specific source); the instruction classes of chapter 5

## 3.5 Linking, dispatch and indirect branches

- **Direct exits** (jumps and calls with a constant target, fall-through to the next block) first lead to the dispatcher with the guest target. Once the target has a translation, the exit can be patched to jump straight to it: chaining. Invalidation must be able to undo every chain into a removed block, so each block keeps a list of the exits that point into it.
- **Indirect exits** (`ret`, `jmp`/`call` through a register or memory) cannot be chained. They look up the guest target in a fast table, for example a direct-mapped table indexed by some bits of the guest address, each entry tagged with the full guest address. A tag mismatch or an empty slot falls back to the dispatcher.
- **The lookup must not change the guest's flags.** The flags live in RFLAGS across the whole block, and a `cmp` would destroy them. Use instructions that write no flags (`lea`, `mov`, and `jrcxz`/`jecxz`, which test only RCX/ECX, so guest ECX has to be moved out of RCX first), or save and restore the flags around the compare. `lahf` plus `seto` is cheaper than `pushf`/`popf`, but `lahf`/`sahf` need a CPUID bit in 64-bit mode.
- **Returns** are indirect branches too. A shadow return stack (remember the host address for each guest `call`, check it at `ret`) is a known speed-up; it is not needed to start with.

Sources:
- Intel SDM Vol. 2, instruction pages of LEA, MOV, JMP and Jcc/JrCXZ ("Flags Affected: None")
- Intel SDM Vol. 1 §7.3.14 (LAHF/SAHF in 64-bit mode need CPUID.80000001H:ECX.LAHF_SAHF_64[0])

## 3.6 Flags

Because the host computes the arithmetic flags with the same instructions, copied instructions produce exactly the guest's flags. The problems are elsewhere:

- Code the translator inserts between guest instructions must not change flags (3.5), unless the guest overwrites the flags before it reads them (for example, the next guest instruction writes all six arithmetic flags and reads none). Proving that is an optional optimisation, not something to start with.
- Instructions whose 64-bit form differs (chapter 5) must be expanded so that they produce the same flags as the 32-bit instruction. Example: INC/DEC must keep CF untouched, which the two-byte form does.
- Flags the manual calls "undefined" (after BCD adjust, shifts by more than the width, multiplications) are still deterministic on real hardware, and programs occasionally depend on them. Match the reference CPU, not your reading of the manual (pitfall 16).
- The system flags (TF, AC, ID, IOPL, IF) cannot live in RFLAGS the same way. TF would single-step the translated code, not the guest. Keep them in the per-thread state and act on them in the dispatcher.

Sources:
- Intel SDM Vol. 2D Appendix A, Table A-2 (INC/DEC through Group 4/5 in 64-bit mode)
- Intel SDM Vol. 2A, INC and DEC instruction pages (CF not affected)

## 3.7 Precise guest state at a fault

A host fault in translated code must look, to the guest, like the fault of one guest instruction, with the guest state the hardware would have shown. For a fault-class exception that is the state before the instruction; for a trap-class exception it is the state after it.

What makes this possible:

- **A map per block** from host code offsets to guest instruction addresses. A host RIP inside a block's code gives the guest EIP.
- **Expansions that fault before they change guest state.** When one guest instruction becomes several host instructions, do every memory access that can fault before any register or flag the guest can see changes. Example: a 32-bit push stores first and adjusts ESP after. Where that order is impossible, record per host instruction a small fix-up the fault mapper applies (for instance "scratch register X holds the old value of guest register Y", or "the guest flags are on the host stack").
- **Fixed register mapping (3.3):** the guest registers are read straight out of the faulting host context.
- **Faults that are not the guest's:** a fault in the translator's own C code, or at a host address in the cache that is not inside any block, is a bug. Leave it as a 64-bit exception, so Wine's normal crash handling shows it.

The guest-visible exception record needs the guest instruction address. The faulting data address of an access violation needs no change, because guest addresses are host addresses (6.1). The FS-relative accesses (5.5) are computed as real linear addresses, so they report correctly too.

Sources:
- Intel SDM Vol. 3A §7.5, Table 7-1 (faults restart at the instruction, traps report the next one)
- `dlls/wow64cpu/cpu.c:408-438` (what wow64cpu does with the hardware's own precise state)

## 3.8 Threads and locking

- The code cache and directory are shared by all threads of the process. Translation, linking and invalidation take one lock. Make it recursive, or structure the code so that an invalidation reached while the lock is held cannot deadlock.
- A thread can be stopped anywhere, also inside the translator: while it takes the lock, holds it or gives it back (4.8, pitfall 43). The kind of lock does not change that. In Wine's critical section and in its SRW lock alike, a thread owns the lock from its successful compare-exchange on. A waiter woken by a critical section's release has to win the release flag first, like any thread that arrives then, and an SRW waiter tries again after every wake. So a waiter stopped before it wins takes nothing, but a thread stopped between winning and giving the lock back blocks every other thread with either lock. Both also wait through ntdll's wait-on-address code, the other trap of pitfall 43. What helps is keeping stopped threads out of that whole stretch (4.8). With an SRW lock, a registered exclusive waiter, even a stopped one, also keeps shared acquirers out. Wine's SRW lock is not recursive: to use it where recursion is needed, keep an owner and a depth next to it.
- Readers do not take the lock. The indirect-branch table and the chained jumps are read and followed by running threads at any time. Every change to them must leave each entry valid at every moment: either the old target or the new one.
- Removed blocks cannot be freed at once. Another thread may be executing in one, or may fault in one and need its fault map. Keep removed blocks' code and metadata until no thread can be in them. The simplest approach is never to reuse cache space, until a flush when the cache is full, done when all threads are outside translated code (pitfall 34); or reuse it one region at a time (6.3).
- Patching an exit jump that another thread might be executing is cross-modifying code (6.3).

Sources:
- Intel SDM Vol. 3A §11.1.3 (cross-modifying code)
- `dlls/ntdll/sync.c:170-188` (`wait_semaphore`: every waiter, the woken one too, competes for the release flag with a compare-exchange, :179, and waits again through `RtlWaitOnAddress`, :183), `:330-342` (`RtlpUnWaitCriticalSection`: sets the flag and wakes one waiter, :338-339), `:249`, `:290` (`LockSemaphore` is only ever set to 0, so the semaphore branch is not taken), `:348-383` (`RtlEnterCriticalSection`: the owner is recorded after the wait returns, :380-381)
- `dlls/ntdll/sync.c:511-544` (`RtlAcquireSRWLockExclusive`: registers as an exclusive waiter at :515, owns the lock from its compare-exchange at :539, tries again after every wake), `:553-583` (`RtlAcquireSRWLockShared` waits while exclusive waiters are registered, :567)

## 3.9 General JIT techniques

These are common techniques, listed so their names can be looked up. None of them is needed to reach the milestones of chapter 8.

- **Translate on first execution.** Translate a block the first time it is reached, not the whole image. Most code in a DLL never runs.
- **Hot-path superblocks / traces.** Join blocks that usually follow each other into one longer translation. It helps loops; it complicates invalidation.
- **Indirect-branch inline caches.** Remember the last target of each indirect branch site at the site itself, and compare against it before the table lookup.
- **Shadow return stack** (3.5).
- **Dead-flag elimination** (3.6).
- **Statistics first.** Count dispatcher entries, translations, misses of the indirect table and helper calls per run. Without numbers it is not clear where time goes.

Sources:
- general compiler and binary-translation knowledge (no specific source)
