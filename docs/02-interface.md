# 2. The BTCpu interface

All code blocks in this chapter are verbatim quotes from Wine (LGPL-2.1-or-later), tag `wine-11.23`. Each block is followed by its sources, one entry per block line or run of lines. Nothing in a block was written for this document.

## 2.1 How wow64.dll finds the CPU DLL

`process_init` in `wow64.dll` loads the CPU DLL from the 64-bit system directory, under the name from 1.1. It then looks up each export by name. A missing optional export just leaves the pointer NULL. The pointers are declared like this:

```c
static void *   (WINAPI *pBTCpuGetBopCode)(void);
static NTSTATUS (WINAPI *pBTCpuGetContext)(HANDLE,HANDLE,void *,void *);
static BOOLEAN  (WINAPI *pBTCpuIsProcessorFeaturePresent)(UINT);
static void     (WINAPI *pBTCpuProcessInit)(void);
static NTSTATUS (WINAPI *pBTCpuSetContext)(HANDLE,HANDLE,void *,void *);
static void     (WINAPI *pBTCpuThreadInit)(void);
static void *   (WINAPI *p__wine_get_unix_opcode)(void);
void     (WINAPI *pBTCpuFlushInstructionCache2)( const void *, SIZE_T ) = NULL;
void     (WINAPI *pBTCpuFlushInstructionCacheHeavy)( const void *, SIZE_T ) = NULL;
NTSTATUS (WINAPI *pBTCpuNotifyMapViewOfSection)( void *, void *, void *, SIZE_T, ULONG, ULONG ) = NULL;
void     (WINAPI *pBTCpuNotifyMemoryAlloc)( void *, SIZE_T, ULONG, ULONG, BOOL, NTSTATUS ) = NULL;
void     (WINAPI *pBTCpuNotifyMemoryDirty)( void *, SIZE_T ) = NULL;
void     (WINAPI *pBTCpuNotifyMemoryFree)( void *, SIZE_T, ULONG, BOOL, NTSTATUS ) = NULL;
void     (WINAPI *pBTCpuNotifyMemoryProtect)( void *, SIZE_T, ULONG, BOOL, NTSTATUS ) = NULL;
void     (WINAPI *pBTCpuNotifyProcessExecuteFlagsChange)(ULONG) = NULL;
void     (WINAPI *pBTCpuNotifyReadFile)( HANDLE, void *, SIZE_T, BOOL, NTSTATUS ) = NULL;
void     (WINAPI *pBTCpuNotifyUnmapViewOfSection)( void *, BOOL, NTSTATUS ) = NULL;
NTSTATUS (WINAPI *pBTCpuResetToConsistentState)( EXCEPTION_POINTERS * ) = NULL;
void     (WINAPI *pBTCpuUpdateProcessorInformation)( SYSTEM_CPU_INFORMATION * ) = NULL;
void     (WINAPI *pBTCpuSimulate)(void);
void     (WINAPI *pBTCpuProcessTerm)( HANDLE, BOOL, NTSTATUS ) = NULL;
void     (WINAPI *pBTCpuThreadTerm)( HANDLE, LONG ) = NULL;
```

Sources:
- Lines 1-7: `dlls/wow64/syscall.c:98-104`
- Lines 8-22: `dlls/wow64/syscall.c:106-120`

The CPU DLL exports functions with these names without the leading `p`, with these signatures and the `WINAPI` calling convention. In `I386_CONTEXT` terms, the `void *` context parameters of `BTCpuGetContext`/`BTCpuSetContext` are `I386_CONTEXT *` (wow64cpu declares them that way). wow64cpu's export list, as a model for the `.spec` file:

```
@ stdcall BTCpuGetBopCode()
@ stdcall BTCpuGetContext(long long ptr ptr)
@ stdcall BTCpuIsProcessorFeaturePresent(long)
@ stdcall BTCpuProcessInit()
@ stdcall BTCpuResetToConsistentState(ptr)
@ stdcall BTCpuSetContext(long long ptr ptr)
@ stdcall -norelay BTCpuSimulate()
@ stdcall __wine_get_unix_opcode()
```

Sources:
- Lines 1-7: `dlls/wow64cpu/wow64cpu.spec:1-7`
- Line 8: `dlls/wow64cpu/wow64cpu.spec:11`

`BTCpuSimulate` is `-norelay` there: a relay thunk around a function that never returns normally and is unwound through would get in the way. wow64cpu also exports `BTCpuTurboThunkControl`, but `wow64.dll` in 11.23 never looks it up (it is not in `process_init`'s list), so it can be left out.

Sources:
- `dlls/wow64/syscall.c:1014-1041` (the lookups), `dlls/wow64cpu/wow64cpu.spec:8`, `dlls/wow64cpu/cpu.c:399` (`BTCpuSetContext` takes `I386_CONTEXT *`)

### Which exports are required

| Export | wow64 checks for NULL? | Called from |
|---|---|---|
| `BTCpuProcessInit` | no | `process_init`, once, before any 32-bit code runs |
| `BTCpuGetBopCode` | no | `process_init`, `init_image_mapping`, `thread_init` |
| `__wine_get_unix_opcode` | no | `process_init` |
| `BTCpuGetContext`, `BTCpuSetContext` | no | everywhere wow64 reads or changes the 32-bit context: thread start, exceptions, APCs, callbacks, `NtContinue`, `NtRaiseException` |
| `BTCpuSimulate` | no | `cpu_simulate`, in a loop |
| `BTCpuResetToConsistentState` | no (the x86-64 `Wow64PrepareForException` calls through the pointer directly) | every exception raised on the thread, before 64-bit dispatch |
| `BTCpuThreadInit` | yes | `thread_init`, each new thread |
| `BTCpuIsProcessorFeaturePresent` | yes | `NtWow64IsProcessorFeaturePresent` |
| `BTCpuNotifyMemoryAlloc`, `...Free`, `...Protect` | yes | `NtAllocateVirtualMemory(Ex)`, `NtFreeVirtualMemory`, `NtProtectVirtualMemory` thunks, before and after the call |
| `BTCpuNotifyUnmapViewOfSection` | yes | `NtUnmapViewOfSection(Ex)` thunks, current process only, before and after |
| `BTCpuNotifyMapViewOfSection` | yes | image mapping notification |
| `BTCpuFlushInstructionCache2` | yes | `NtFlushInstructionCache` thunk |
| `BTCpuFlushInstructionCacheHeavy`, `BTCpuNotifyMemoryDirty` | yes | cross-process work items only; nothing in Wine 11.23 posts those two kinds (6.5) |
| `BTCpuNotifyReadFile` | yes | `NtReadFile` thunk |
| `BTCpuNotifyProcessExecuteFlagsChange` | yes | `NtSetInformationProcess(ProcessExecuteFlags)` |
| `BTCpuUpdateProcessorInformation` | yes | `NtQuerySystemInformation` processor queries |
| `BTCpuProcessTerm`, `BTCpuThreadTerm` | yes | process and thread termination thunks |

Sources:
- `dlls/wow64/syscall.c:1047` (`pBTCpuProcessInit()`), `:1055-1056`, `:888`, `:1079`, `:1081`, `:877`
- `dlls/wow64/syscall.c:1505-1544` (`Wow64PrepareForException`, x86-64 version calls `pBTCpuResetToConsistentState` without a check)
- `dlls/wow64/syscall.c:1264-1272` (`cpu_simulate` loop, x86-64)
- `dlls/wow64/virtual.c:162,168,207,213` (alloc), `:277` (flush), `:328,334` (free), `:455-456` (map view), `:563,569` (protect), `:854-875` (unmap)
- `dlls/wow64/file.c:680,683`, `dlls/wow64/process.c:952-953,1151-1166`, `dlls/wow64/system.c:343`
- `dlls/wow64/syscall.c:1567-1629` (`Wow64ProcessPendingCrossProcessItems`: the only caller of `...Heavy` and `...Dirty`)

## 2.2 The CPU area

Each WoW64 thread has a CPU area at the top of its 64-bit stack. The 64-bit TEB's `TlsSlots[WOW64_TLS_CPURESERVED]` points to it. It holds a small header, then the 32-bit `I386_CONTEXT`, then a `CONTEXT_EX` and the XSAVE area when the system has extended state. This is where wow64 and the Unix side of ntdll read and write the thread's 32-bit state.

```c
typedef struct _WOW64_CPURESERVED
{
    USHORT          Flags;
    USHORT          Machine;
    /* CONTEXT context */
    /* CONTEXT_EX *context_ex */
} WOW64_CPURESERVED, *PWOW64_CPURESERVED;

#define WOW64_CPURESERVED_FLAG_RESET_STATE 1

typedef struct _WOW64_CPU_AREA_INFO
{
    void              *Context;
    void              *ContextEx;
    void              *ContextFlagsLocation;
    WOW64_CPURESERVED *CpuReserved;
    ULONG              ContextFlag;
    USHORT             Machine;
    void              *CpuAreaEnd;
} WOW64_CPU_AREA_INFO, *PWOW64_CPU_AREA_INFO;
```

Sources:
- Lines 1-20: `include/winternl.h:4437-4456`

```c
#define WOW64_TLS_CPURESERVED      1
#define WOW64_TLS_TEMPLIST         3
#define WOW64_TLS_USERCALLBACKDATA 5
#define WOW64_TLS_APCLIST          7
#define WOW64_TLS_FILESYSREDIR     8
#define WOW64_TLS_WOW64INFO        10
NTSYSAPI NTSTATUS  WINAPI RtlWow64GetCpuAreaInfo(WOW64_CPURESERVED*,ULONG,WOW64_CPU_AREA_INFO*);
NTSYSAPI NTSTATUS  WINAPI RtlWow64GetCurrentCpuArea(USHORT*,void**,void**);
NTSYSAPI NTSTATUS  WINAPI RtlWow64GetThreadContext(HANDLE,WOW64_CONTEXT*);
NTSYSAPI NTSTATUS  WINAPI RtlWow64SetThreadContext(HANDLE,const WOW64_CONTEXT*);
```

Sources:
- Lines 1-6: `include/winternl.h:1317-1322`
- Lines 7-9: `include/winternl.h:5542-5544`
- Line 10: `include/winternl.h:5551`

What the Unix side does with the CPU area, and what a CPU DLL must therefore assume:

- **Reading the context of the current thread** (`RtlWow64GetThreadContext` → `NtQueryInformationThread(ThreadWow64Context)`): the integer and control registers come from the CPU area. The x87/SSE/AVX state comes from the thread's 64-bit syscall frame, which holds the hardware FP registers as they were when the thread entered the Wine call. So Wine treats the hardware FP registers as the guest's FP state.
- **Writing the context of the current thread**: integer and control registers go into the CPU area. FP state goes into the syscall frame and is loaded into the hardware registers when that Wine call returns. If the control registers are written, Wine sets `WOW64_CPURESERVED_FLAG_RESET_STATE`. For DS, ES and GS Wine always stores its 64-bit data selector, and for FS its own FS value, whatever the caller passed.
- **Another thread's context** goes through the wineserver. The target thread answers from its suspend point: it sends its 64-bit context and, for WoW64 threads, the 32-bit context taken from its CPU area. Section 4.8 covers what that means for a translator.
- The CPU area is set up at thread creation. Its 32-bit context starts with `Eip` = 32-bit `RtlUserThreadStart`, `SegCs` = Wine's 32-bit code selector (0 on OpenBSD, which never sets one), `SegSs` = the 64-bit data selector, `SegFs` = the thread's FS value (the fork's placeholder on OpenBSD).

Sources:
- `dlls/ntdll/unix/thread.c:1203-1230` (`init_thread_stack`: 64-bit stack above 4 GB, CPU area at its top, `TlsSlots[WOW64_TLS_CPURESERVED]`)
- `dlls/ntdll/process.c:171-201` (`RtlWow64GetCpuAreaInfo`: layout and alignment), `:207-219`, `:225-237`
- `dlls/ntdll/unix/signal_x86_64.c:1212-1316` (`set_thread_wow64_context`: CPU area for registers, `frame->xsave` for FP, `RESET_STATE` at :1271, DS/ES/GS/FS at :1274-1278), `:1318-1420` (`get_thread_wow64_context`)
- `dlls/ntdll/unix/signal_x86_64.c:2915-2935` (initial 32-bit context, `SegCs = cs32_sel` at :2926)
- `dlls/ntdll/unix/thread.c:1094-1131` (`contexts_to_server`/`contexts_from_server`: a suspended thread reports and receives the CPU-area context)

## 2.3 Process information and flags

```c
typedef struct _WOW64INFO
{
    ULONG     NativeSystemPageSize;
    ULONG     CpuFlags;
    ULONG     Wow64ExecuteFlags;
    ULONG     unknown;
    ULONGLONG SectionHandle;
    ULONGLONG CrossProcessWorkList;
    USHORT    NativeMachineType;
    USHORT    EmulatedMachineType;
} WOW64INFO;
C_ASSERT( sizeof(WOW64INFO) == 40 );

#define WOW64_CPUFLAGS_MSFT64   0x01
#define WOW64_CPUFLAGS_SOFTWARE 0x02
```

Sources:
- Lines 1-15: `include/winternl.h:4458-4472`

`wow64.dll` stores a pointer to this structure in `TlsSlots[WOW64_TLS_WOW64INFO]` before it loads the CPU DLL. `BTCpuProcessInit` sets `CpuFlags`: wow64cpu sets `WOW64_CPUFLAGS_MSFT64`. A translator should set `WOW64_CPUFLAGS_SOFTWARE`, which changes two things in wow64:

1. When it builds the 32-bit exception frame for `EXCEPTION_BREAKPOINT`, it subtracts one from the context's `Eip`. A software CPU therefore reports a breakpoint with `Eip` after the `int3`, as the hardware trap does, and wow64 turns that into the Windows convention.
2. It creates the cross-process work list (a shared section other processes can post memory-change notices into; see 6.6).

Sources:
- `dlls/wow64/syscall.c:1004-1012` (`wow64info` and the TLS slot), `:1058`, `:259-261`
- `dlls/wow64cpu/cpu.c:322`

## 2.4 The functions the CPU DLL calls

```c
void *    WINAPI Wow64AllocateTemp(SIZE_T);
void      WINAPI Wow64ApcRoutine(ULONG_PTR,ULONG_PTR,ULONG_PTR,CONTEXT*);
NTSTATUS  WINAPI Wow64KiUserCallbackDispatcher(ULONG,void*,ULONG,void**,ULONG*);
void      WINAPI Wow64PassExceptionToGuest(EXCEPTION_POINTERS*);
void      WINAPI Wow64PrepareForException(EXCEPTION_RECORD*,CONTEXT*);
void      WINAPI Wow64ProcessPendingCrossProcessItems(void);
NTSTATUS  WINAPI Wow64RaiseException(int,EXCEPTION_RECORD*);
NTSTATUS  WINAPI Wow64SystemServiceEx(UINT,UINT*);
NTSTATUS (WINAPI *__wine_unix_call_dispatcher)( unixlib_handle_t, unsigned int, void * ) = NULL;
```

Sources:
- Lines 1-8: `include/winternl.h:4475-4482`
- Line 9: `dlls/ntdll/loader.c:73`

Of these, a CPU DLL uses:

- `Wow64SystemServiceEx(number, args)`: runs one 32-bit system call. `number` is the value 32-bit ntdll put in EAX. Bits 12-13 select the table (ntdll or win32u), bits 0-11 the entry. `args` points at the 32-bit arguments on the guest stack. It returns the NTSTATUS for EAX.
- `__wine_unix_call_dispatcher(handle, code, args)` from 64-bit ntdll: runs one Unix library call for 32-bit code. wow64cpu reads the pointer from 64-bit ntdll's export of the same name in `BTCpuProcessInit`.
- `Wow64RaiseException(interrupt, record)`: raises a guest exception for an interrupt or trap number the CPU detected itself (0 divide, 1 single step, 3 breakpoint, 4 overflow, 5 bounds, 6 invalid opcode, 9 coprocessor segment overrun as an FP invalid operation, 0xc stack, 0xd privileged instruction, 0x29 fast fail, 0x2d debug service; anything else becomes an access violation). These are not the exceptions a native `INT n` gets; 5.9 says how to report `INT n`. Pass -1 to raise the prepared `record` with the current 32-bit context. It reads the context through `BTCpuGetContext`, so the CPU area must be current before the call. It expects `Eip` where the hardware would leave it: after the instruction for traps (for 3 it reports `Eip - 1` as the exception address, and 1 is single step), and at the instruction for faults. For a software interrupt `int n` other than `int3`, report `Eip` at the `int` instruction, as for a fault: on the host such an instruction has no user gate and raises a protection fault there. For 0x2d wow64 adds 3 to `Eip` itself. `into` is a trap (`Eip` after it), and the translator has to raise it itself, since it is invalid in 64-bit mode (5.3).
- `Wow64ProcessPendingCrossProcessItems()`: drains the cross-process work list into the CPU DLL's own `Notify*` and `Flush*` exports. Only the CPU DLL calls it, at a time it chooses.
- `Wow64PrepareForException` and `Wow64PassExceptionToGuest` are called by ntdll and by wow64's own `cpu_simulate` handler, not by the CPU DLL.

Sources:
- `dlls/wow64/syscall.c:1208-1222` (`Wow64SystemServiceEx`), `:1632-1716` (`Wow64RaiseException`, interrupt table at :1650-1705)
- Intel SDM Vol. 3A §7.5, Table 7-1 (which exceptions are faults and which are traps)
- OpenBSD `sys/arch/amd64/amd64/machdep.c:1888-1893` (of the 32 exception gates only vector 3 is open to user mode)
- `dlls/wow64cpu/cpu.c:324-326` (reading `__wine_unix_call_dispatcher`), `:263`
- `dlls/wow64/syscall.c:1567-1629`

## 2.5 The two entry points 32-bit ntdll uses

`BTCpuGetBopCode()` and `__wine_get_unix_opcode()` each return an address below 4 GB. `process_init` writes them, as 32-bit values, into 32-bit ntdll's `__wine_syscall_dispatcher` and `__wine_unix_call_dispatcher` variables. The bop address is also written into 32-bit ntdll's `Wow64Transition` export and into each thread's 32-bit TEB `WOW32Reserved` field. 32-bit code only ever calls these addresses. A translator never has to put runnable code there: it can recognise the address as a branch target, the way any other guest address is looked up, and handle it in the dispatcher (4.4).

What the guest stack looks like on arrival:

| Entry | Registers | Stack at entry | Returns to | ESP after |
|---|---|---|---|---|
| syscall (bop) | EAX = syscall number | [ESP] = return address into the syscall stub; [ESP+4] = the stub's return address; arguments from [ESP+8] | [ESP] (the stub then does `ret n`) | ESP + 4 |
| Unix call | none | [ESP] = return address; [ESP+4] = 64-bit library handle; [ESP+12] = function code; [ESP+16] = argument pointer (stdcall) | [ESP] | ESP + 20 |

The syscall stub in 32-bit ntdll loads the number into EAX and calls through `__wine_syscall_dispatcher` (directly, or through a one-instruction helper that jumps through it). wow64cpu's two entry routines read exactly these offsets: return address at [ESP], ESP + 4 and the arguments at ESP + 8 for a syscall; the handle at ESP + 4, the code at + 12, the argument pointer at + 16 and ESP + 20 for a Unix call.

Sources:
- `dlls/wow64/syscall.c:1053-1056`, `:882-889` (`init_image_mapping`), `:1079` (`WOW32Reserved`)
- `include/wine/asm.h:228-248` (32-bit syscall stubs, PIC and non-PIC)
- `dlls/wow64cpu/cpu.c:186-196` (syscall: return address, ESP + 4, arguments at + 8), `:254-263` (Unix call: return address, ESP + 20, handle, code, arguments)

## 2.6 What each function has to do

### BTCpuProcessInit

Runs once, early, on the first thread, before any 32-bit code. Use it to:

- set `WOW64_CPUFLAGS_SOFTWARE` in `WOW64INFO.CpuFlags` (2.3);
- read 64-bit ntdll's `__wine_unix_call_dispatcher` pointer;
- reserve the two entry addresses below 4 GB. They must be addresses no guest code can occupy, so reserve or allocate them; they need not be executable;
- set up the translator's process-wide state: the code cache (6.3), the block lookup structures, locks, and the host CPU feature checks the emitter depends on.

wow64 learns the guest's stack selector right after this call (it reads the 32-bit context and remembers `SegSs`), so the CPU area's `SegSs` must not be changed afterwards (pitfall 3).

Sources:
- `dlls/wow64/syscall.c:1047-1066` (order: `BTCpuProcessInit`, then the entry addresses, then `ss32_sel` from the 32-bit context)
- `dlls/wow64cpu/cpu.c:304-350`

### BTCpuThreadInit

Runs on each new thread before its first `BTCpuSimulate`. Create the per-thread translator state here, or lazily at the first `BTCpuSimulate`. wow64 calls it right after setting `WOW32Reserved` and before it rewrites the initial context to enter 32-bit `LdrInitializeThunk`.

Sources:
- `dlls/wow64/syscall.c:1077-1104`

### BTCpuGetContext / BTCpuSetContext

wow64 calls these with `GetCurrentThread()` for its own use. The simplest correct implementation is the one wow64cpu uses: forward to `RtlWow64GetThreadContext`/`RtlWow64SetThreadContext`. That works only if the CPU area is the complete, current guest state every time wow64 can look at it. Chapter 4 calls this the synchronisation rule: the guest state is written to the CPU area before any call into wow64 or Wine, and read back from the CPU area after it.

Sources:
- `dlls/wow64cpu/cpu.c:388-402`

### BTCpuSimulate

Called by wow64's `cpu_simulate` loop. It must start running the guest from the context in the CPU area. In practice it never returns: it leaves only through a Wine call that does not come back (thread exit, `NtContinue` of an APC frame), or through an exception unwound past it. If it ever returns, `cpu_simulate` calls it again. On entry, clear `RESET_STATE`: the whole context is being loaded anyway.

It is entered again, on the same thread, for every user callback and every APC, while an outer `BTCpuSimulate` is still on the stack waiting in a Wine call (4.6). The per-thread state must therefore allow nesting. Anything that describes "where to go back to" in host terms, such as a saved host stack pointer, belongs to one nesting level, not to the thread.

Sources:
- `dlls/wow64/syscall.c:1264-1272` (loop), `:1310-1386` (`Wow64ApcRoutine` calls `cpu_simulate`), `:1396-1488` (`Wow64KiUserCallbackDispatcher` calls `cpu_simulate` under `setjmp`)
- `dlls/wow64cpu/cpu.c:279-296`

### BTCpuResetToConsistentState

Called for every exception on the thread, from 64-bit `KiUserExceptionDispatcher` through `Wow64PrepareForException`, before any 64-bit handler runs. It receives the 64-bit exception record and context.

- If the fault is not in translated code (Wine's own 64-bit code, or the CPU DLL's C code), return and change nothing.
- If it is in translated code: work out the guest state at the faulting guest instruction (3.7), store it in the CPU area (with `RtlWow64SetThreadContext`, so the FP state goes through Wine's path too), and set the record's `ExceptionAddress` to the guest address. Then rewrite the 64-bit context so that 64-bit unwinding from it reaches `BTCpuSimulate`'s frame and from there wow64's `cpu_simulate`, whose handler passes the exception to the 32-bit code. The machine frame that follows the exception record must be rewritten the same way. wow64cpu does both for its own world: it points `Rip` at its syscall entry routine, whose unwind data describes `BTCpuSimulate`'s frame, and it patches the machine frame's `rip` and `rsp`.
- Clear TF and AC in the guest flags, as wow64cpu does.

Sources:
- `dlls/wow64/syscall.c:1505-1550` (`Wow64PrepareForException`), `:1272-1286` (`cpu_simulate_handler` → `Wow64PassExceptionToGuest` → `RtlUnwind` back to the loop), `:1556-1562`, `:195-268` (`call_user_exception_dispatcher`)
- `dlls/wow64cpu/cpu.c:408-438`

### BTCpuIsProcessorFeaturePresent, BTCpuUpdateProcessorInformation

The guest's instructions run on the host CPU, so the host's features are the guest's: answer with `RtlIsProcessorFeaturePresent`, as wow64cpu does. Hide a feature only if the translator cannot handle its instructions, and then hide it from CPUID too (5.8). `BTCpuUpdateProcessorInformation` can be left out: wow64 calls it to adjust what `SystemCpuInformation` returns, and the feature bits there name neither of the features a translator is likely to hide (AVX-512F, MOVDIR64B).

This function is what 32-bit programs reach: in 32-bit ntdll, `RtlIsProcessorFeaturePresent` is the system call `NtWow64IsProcessorFeaturePresent`, and wow64 answers that by calling this export. Code that reads the `ProcessorFeatures` array of the shared user data page itself gets what Wine wrote there from the host's CPUID, and so does a query of `SystemProcessorFeaturesInformation`, which wow64 passes straight through; no export of the CPU DLL changes either.

Sources:
- `dlls/wow64cpu/cpu.c:380-385`, `dlls/wow64/system.c:340-344` (`SystemCpuInformation` and `BTCpuUpdateProcessorInformation`), `:336-338` (`SystemProcessorFeaturesInformation` passed through), `dlls/ntdll/unix/system.c:458-497` (`get_cpu_features`: no AVX-512 or MOVDIR64B bit)
- `dlls/ntdll/signal_i386.c:445-448` (32-bit `RtlIsProcessorFeaturePresent`), `dlls/wow64/syscall.c:873-878` (`wow64_NtWow64IsProcessorFeaturePresent`)
- `include/ddk/wdm.h:1403` (`ProcessorFeatures` at 0x274), `dlls/ntdll/unix/system.c:549-584` (`init_shared_data_cpuinfo` fills it from the host's CPUID, AVX-512F at :582, MOVDIR64B at :584)

### The memory notifications

`BTCpuNotifyMemoryAlloc`, `...Free`, `...Protect`, `BTCpuNotifyUnmapViewOfSection` and `BTCpuNotifyReadFile` come twice: once before the operation (`is_post` FALSE) and once after (`is_post` TRUE, with the status). The others come once: `BTCpuFlushInstructionCache2` before the flush, `BTCpuNotifyProcessExecuteFlagsChange` after a successful change, and `BTCpuNotifyMapViewOfSection` after an image of the guest's machine type has been mapped (if it returns a failure status, wow64 unmaps the view again and the call fails with that status). Use them to drop translations of guest code that went away or changed (6.4):

- `BTCpuNotifyMemoryFree`, `BTCpuNotifyUnmapViewOfSection`: the range is gone, so drop its translations. For an unmap only the base address is passed; find the view's extent before it goes (in the "before" call).
- `BTCpuNotifyMemoryProtect`: a protection change often means the program is patching code (unprotect, write, protect again). Dropping the range's translations is the safe answer.
- `BTCpuFlushInstructionCache2`: the program says it changed code here. Drop translations in the range.
- `BTCpuNotifyMemoryAlloc`, `BTCpuNotifyMapViewOfSection`, `BTCpuNotifyReadFile`: new contents can appear at an address that held translated code (memory reused, a file read into a code buffer). Dropping is cheap when nothing there was translated.

Sources:
- `dlls/wow64/virtual.c` (lines listed in 2.1), `:451-459` (map notification: images of the current machine only, failure unmaps), `dlls/wow64/file.c:680-683`, `dlls/wow64/process.c:950-954`

### BTCpuProcessTerm, BTCpuThreadTerm

Optional. Use them to free per-thread state and to write statistics or logs. A thread may also disappear without `BTCpuThreadTerm`, for example when the process is killed.

Sources:
- `dlls/wow64/process.c:1151-1166`
