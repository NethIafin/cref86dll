# 5. Instructions

This chapter says, for every one-byte and two-byte opcode, what has to happen to a 32-bit instruction so that it runs correctly as 64-bit code. The other opcode maps and encodings are given as classes with their exceptions.

Everything here describes single instructions as Intel documents them. The reference is the Intel SDM, Volume 2 (instruction pages, Chapter 2 "Instruction Format" and Appendix A "Opcode Map"), Volume 1 §3.3.7 and §3.4.1.1, and Volume 3A for system behaviour. Where the manual leaves behaviour open (undefined flags, partial updates on a fault), the text says so; match a real 32-bit CPU there (8.3).

## 5.1 Conversion classes

| Class | Meaning |
|---|---|
| **C** | Copy. Same operation and same bytes in 64-bit mode. Only the operand rewriting of 5.4 applies (memory operands, ESP, `fs:`). |
| **R** | Re-encode. Same operation, but in 64-bit mode the bytes mean something else or are invalid, so another encoding of the same operation is used. |
| **S** | Stack. Implicit 32-bit stack accesses. 64-bit mode has no 32-bit push or pop, so the access is expanded (5.6). |
| **B** | Branch. Ends the block; the target is a guest address (5.5). |
| **G** | Segment or far transfer. Uses the guest's segment state kept by the translator (5.7). |
| **H** | Helper. No 64-bit equivalent: expand into several host instructions or call C (5.8). |
| **X** | Exception. Raises a guest exception (5.9). |
| **F** | Floating point or vector. Copy with the rules of 5.11. |
| **U** | Invalid in 32-bit mode, or its bytes would do something harmful in 64-bit mode: raise an invalid-opcode exception. Never copy. |
| **P** | Prefix. |
| **E** | Escape to another opcode map. |

Superscripts from the SDM's opcode tables that decide the class:

- **i64**: invalid or not encodable in 64-bit mode (and 40-4F become REX prefixes);
- **o64**: only valid in 64-bit mode;
- **d64**: defaults to 64-bit operand size in 64-bit mode and cannot encode 32-bit;
- **f64**: operand size forced to 64 bits in 64-bit mode.

Any i64 opcode needs R, S, G, H or X. Any d64 or f64 opcode touches the stack or RIP and needs S or B. An o64 opcode is U for the guest.

Sources:
- Intel SDM Vol. 2D Appendix A §A.2.5, Table A-1 (superscripts)

## 5.2 Decoding 32-bit code

A decoder for 32-bit mode differs from a 64-bit one in these places:

- **No REX.** 40-4F are INC and DEC.
- **62, C4 and C5 depend on the next byte.** In 32-bit mode they are BOUND, LES and LDS when the ModRM `mod` field is not 11b. They are EVEX (62) and VEX (C4, C5) prefixes when it is 11b, which the register forms of BOUND/LES/LDS cannot use.
- **D5 is AAD.** On CPUs with APX, D5 is the REX2 prefix, but only in 64-bit mode.
- **8F** is POP Ev only when ModRM `reg` is 0. Other values are AMD's XOP prefix; on Intel CPUs they are invalid.
- **Default sizes are 32 bits.** 66 selects 16-bit operands and 67 selects 16-bit addressing, which has its own ModRM table (BX+SI, BX+DI, BP+SI, ...; no SIB byte).
- **Immediates:** `Iz` and `Iv` are 4 bytes, or 2 with 66. `moffs` (A0-A3) is 4 bytes, or 2 with 67.
- **Length limit:** an instruction longer than 15 bytes raises #GP. Repeated prefixes count.
- **Several prefixes from the same group** (two segment overrides, F2 and F3 together) are not defined by the manual. Measure what the reference CPU does instead of guessing.
- **Unreadable bytes:** the decoder must not fault (6.2).

Sources:
- Intel SDM Vol. 2A §2.1.1 (prefix groups), §2.1.5 Tables 2-1 and 2-2 (16- and 32-bit ModRM), §2.2.1 (REX limit of 15 bytes, :33670 in the text), §2.3.5.6 (VEX in 32-bit mode aliases LES/LDS, bits [7:6] must be 11b)
- Intel SDM Vol. 2D Table A-2 (62 BOUND i64, C4/C5 LES/LDS i64 with VEX, D5 AAD i64, 8F Grp 1A)

## 5.3 One-byte opcode map

Opcode ranges share a class unless noted.

| Opcode | Instruction (32-bit mode) | In 64-bit mode | Class | Notes |
|---|---|---|---|---|
| 00-05, 08-0D, 10-15, 18-1D, 20-25, 28-2D, 30-35, 38-3D | ADD, OR, ADC, SBB, AND, SUB, XOR, CMP (Eb,Gb / Ev,Gv / Gb,Eb / Gv,Ev / AL,Ib / eAX,Iz) | same | C | LOCK is valid only on the forms with a memory destination, and not on CMP. |
| 06, 07, 0E, 16, 17, 1E, 1F | PUSH ES, POP ES, PUSH CS, PUSH SS, POP SS, PUSH DS, POP DS | i64 | G + S | Push the guest's selector value. For a segment push with 32-bit operand size, recent Intel CPUs write only 16 bits and leave the upper half of the slot alone: match the reference. POP SS delays traps by one instruction. |
| 0F | two-byte escape | same | E | 5.10 |
| 26, 2E, 36, 3E | ES, CS, SS, DS segment override | ignored | P | The guest's segments are flat: drop them. 2E and 3E before Jcc are branch hints. A write through `cs:` raises #GP on hardware; a translator that drops the override performs the write instead (decide whether that matters, and record it). |
| 27, 2F, 37, 3F | DAA, DAS, AAA, AAS | i64 | H | Flags: 5.8. |
| 40-47 | INC r32 | REX prefixes | R | As FF /0. CF stays unchanged in both forms. |
| 48-4F | DEC r32 | REX prefixes | R | As FF /1. |
| 50-57 | PUSH r32 | d64 | S | PUSH ESP pushes the value before the decrement. |
| 58-5F | POP r32 | d64 | S | POP ESP: ESP gets the loaded value. |
| 60 | PUSHA/PUSHAD | i64 | S | The ESP slot holds ESP from before the instruction. |
| 61 | POPA/POPAD | i64 | S | The ESP slot is skipped. Which registers a POPA that faults part way has already changed is not documented: match the reference CPU. |
| 62 | BOUND Gv,Ma (mod ≠ 11b); EVEX (mod = 11b) | EVEX prefix | H; F | Out of range raises #BR (interrupt 5). |
| 63 | ARPL Ew,Gw | MOVSXD | H | Never copy: the bytes mean a different instruction in 64-bit mode. |
| 64 | FS override | FS override with the host's FS base (libc's TCB) | P | Add the 32-bit TEB base instead (5.4). Never pass it on to the host. |
| 65 | GS override | GS override | P | Wine reports the guest's GS as its flat data selector, so the base is 0: drop it. Never let it reach the cache: the fork emulates faulting `gs:` accesses in 64-bit code as 64-bit TEB accesses (6.7). |
| 66 | operand size | same | P | |
| 67 | address size: 16-bit addressing | 32-bit addressing | P | 5.4. |
| 68 | PUSH Iz | d64 | S | |
| 69, 6B | IMUL Gv,Ev,Iz / Gv,Ev,Ib | same | C | |
| 6A | PUSH Ib (sign-extended) | d64 | S | |
| 6C-6F | INS, OUTS | I/O, needs IOPL | X | privileged instruction |
| 70-7F | Jcc rel8 | f64 | B | |
| 80, 81, 83 | Group 1 Eb,Ib / Ev,Iz / Ev,Ib | same | C | |
| 82 | Group 1 Eb,Ib (alias of 80) | i64 | R | As 80. |
| 84, 85 | TEST | same | C | |
| 86, 87 | XCHG Eb,Gb / Ev,Gv | same | C | The memory form is locked even without LOCK. |
| 88-8B | MOV | same | C | |
| 8C | MOV Ev,Sreg | same, but reads host selectors | G | |
| 8D | LEA Gv,M | same | C | No segment base applies, not even with `fs:`. The register form (mod = 11b) is invalid. |
| 8E | MOV Sreg,Ew | same, but loads host segments | G | |
| 8F /0 | POP Ev | d64 | S | With ESP in the address, the address is computed after the increment. |
| 90 | NOP; F3 90 = PAUSE | same | C | |
| 91-97 | XCHG eAX,r32 | same | C | 94 (with ESP) needs the ESP rewrite. |
| 98, 99 | CWDE/CBW, CDQ/CWD | same | C | |
| 9A | CALL far ptr16:32 | i64 | G | |
| 9B | FWAIT | same | F | Reports a pending x87 exception. |
| 9C | PUSHF/PUSHFD | d64 | S + H | 5.8. |
| 9D | POPF/POPFD | d64 | S + H | 5.8. |
| 9E, 9F | SAHF, LAHF | valid only if CPUID.80000001H:ECX[0] | C | |
| A0-A3 | MOV AL/eAX,moffs; MOV moffs,AL/eAX | moffs is 8 bytes | R | Use a ModRM form with a 32-bit absolute address, or 67 with a 4-byte moffs. `fs:` forms (`mov eax, fs:[18h]`) are common in Windows code. |
| A4-A7 | MOVS, CMPS | use RSI/RDI | C | Add 67 so ESI, EDI and ECX are used and wrap at 4 GB. A segment override applies only to the DS:ESI operand. |
| A8, A9 | TEST AL/eAX,imm | same | C | |
| AA-AF | STOS, LODS, SCAS | use RSI/RDI | C | As A4-A7. STOS and SCAS use ES:EDI only (no override). |
| B0-B7 | MOV r8,Ib | same without REX | C | |
| B8-BF | MOV r32,Iz | same | C | BC needs the ESP rewrite. |
| C0, C1, D0-D3 | Group 2 rotates and shifts | same | C | The count is masked to 5 bits in both modes. A count of 0 leaves the flags alone. |
| C2, C3 | RET Iw, RET | f64 | B | |
| C4 | LES Gz,Mp (mod ≠ 11b); 3-byte VEX (mod = 11b) | VEX | G; F | |
| C5 | LDS Gz,Mp (mod ≠ 11b); 2-byte VEX (mod = 11b) | VEX | G; F | |
| C6 /0, C7 /0 | MOV Eb,Ib / Ev,Iz | same | C | |
| C6 F8, C7 F8 | XABORT Ib, XBEGIN Jz | same | H; B | Transactional memory: 5.8. |
| C8 | ENTER Iw,Ib | d64 | S | The nesting level is taken modulo 32. |
| C9 | LEAVE | d64 | S | |
| CA, CB | RET far Iw, RET far | same operation, but host CS | G | |
| CC | INT3 | same | X | breakpoint, a trap |
| CD | INT Ib | same | X | 5.9 |
| CE | INTO | i64 | H | If OF is set: overflow (interrupt 4), a trap. |
| CF | IRET/IRETD | IRETD without REX.W, IRETQ with it; in 64-bit mode it always also pops SS and the stack pointer | G | |
| D4 | AAM Ib | i64 | H | AAM 0 raises #DE. |
| D5 | AAD Ib | i64 (REX2 on APX) | H | |
| D6 | SALC | i64 (UDB, a defined #UD, in 64-bit mode) | H | AL = FFh if CF is set, else 00h. Flags unchanged. |
| D7 | XLAT | uses RBX | C | Add 67. A segment override applies. |
| D8-DF | x87 escape | same | F | |
| E0-E2 | LOOPNE, LOOPE, LOOP rel8 | f64, count in RCX | B | Add 67 to count in ECX. LOOP changes no flags. |
| E3 | JECXZ rel8 (JCXZ with 67) | JRCXZ | B | |
| E4-E7, EC-EF | IN, OUT | I/O, needs IOPL | X | privileged instruction |
| E8 | CALL rel32 | f64 | B | Pushes a 32-bit return address. |
| E9, EB | JMP rel32, JMP rel8 | f64 | B | |
| EA | JMP far ptr16:32 | i64 | G | |
| F0 | LOCK | same | P | Raises #UD unless the instruction is lockable and has a memory destination. |
| F1 | INT1 (ICEBP) | same | X | a debug trap |
| F2, F3 | REPNE, REP/REPE; also mandatory prefixes | same | P | |
| F4 | HLT | same | X | privileged instruction |
| F5 | CMC | same | C | |
| F6, F7 | Group 3: TEST, NOT, NEG, MUL, IMUL, DIV, IDIV | same | C | DIV and IDIV raise #DE, a fault. |
| F8, F9, FC, FD | CLC, STC, CLD, STD | same | C | DF must be cleared before C code runs (5.8). |
| FA, FB | CLI, STI | needs IOPL | X | privileged instruction |
| FE /0, /1 | INC, DEC Eb | same | C | FE /2-/7 are U. |
| FF /0, /1 | INC, DEC Ev | same | C | |
| FF /2 | CALL near Ev | f64: reads 8 bytes | B | Read a 32-bit target. |
| FF /3 | CALL far Mp | | G | |
| FF /4 | JMP near Ev | f64: reads 8 bytes | B | Read a 32-bit target. |
| FF /5 | JMP far Mp | | G | |
| FF /6 | PUSH Ev | d64 | S | With ESP in the address, the address is computed before the decrement. |
| FF /7 | - | - | U | |

Sources:
- Intel SDM Vol. 2D Appendix A, Table A-2 (one-byte map and its superscripts), §A.4 Table A-6 (group encodings)
- Intel SDM Vol. 2A/2B instruction pages: PUSH (PUSH ESP; segment registers with a 16-bit move, :89717 and :89731 in the text), POP (POP ESP; address after the increment, :83313-83316), PUSHA/POPA, ENTER (`NestingLevel := imm8 MOD 32`, :51564), LOOP/LOOPcc and Jcc (count register chosen by address size), MOV (moffs), LEA, LOCK (#UD conditions, :169670), XCHG (implicit lock), LAHF/SAHF
- Intel SDM Vol. 1 §3.3.7 (64-bit address calculation), Vol. 2A §2.2.1.7 (default 64-bit operand size)
- Intel SDM Vol. 3A §3.4.4 (text :157651-157666: ES, DS, SS unused in 64-bit mode; FS and GS bases used)
- `dlls/ntdll/unix/signal_x86_64.c:1274-1278` (Wine stores its flat data selector for the guest's DS, ES and GS)

## 5.4 Operand rewriting

These rules turn a 32-bit memory or register operand into one that means the same thing in 64-bit mode, given the register model of 3.3 (guest ESP in a high register, other guest registers in their own host registers, upper halves zero).

**Memory operands**

- **Address size.** Give every memory operand the 67 prefix. With 67 in 64-bit mode the effective address is computed in 32 bits and zero-extended. A 32-bit sum that overflows therefore wraps at 4 GB exactly as in 32-bit mode, and a negative displacement from a small base gives a high address below 4 GB, not one above it. Without the prefix the sum is computed in 64 bits and can land above 4 GB, where the translator's own memory lives.
- **Absolute addresses.** The 32-bit `[disp32]` form (mod = 00b, r/m = 101b) means RIP-relative in 64-bit mode. Encode it with a SIB byte that has no base and no index instead.
- **ESP as base.** Name the high register that holds guest ESP, through REX.B. ESP cannot be an index in either mode.
- **`fs:`.** In 32-bit mode the linear address is the FS base plus the offset, wrapped at 4 GB. x86 addressing cannot add a third register to base and index, so the sum has to be formed in a scratch register before the access. Three requirements: the sum must wrap at 4 GB (a 32-bit result, not a 64-bit one); forming it must not change the guest's flags (3.6), which rules out ADD; and LOCK stays on the instruction that accesses memory. LEA with a 32-bit destination meets the first two: it sets no flags, and with 32-bit operand size it keeps only the low 32 bits of the address it computes.
- **Other overrides.** Drop them (5.3 rows 26/2E/36/3E/65).
- **16-bit addressing** (guest 67). There is no 16-bit addressing in 64-bit mode. Compute the address with the 16-bit ModRM rules into a scratch register: the sum wraps at 64 KB, then the segment base is added. It is rare. Corners worth testing against the reference CPU: string operations crossing 64 KB, and BT with a register bit offset, whose address sum may wrap to 16 bits.
- **Implicit operands** follow the same rules: string instructions (ESI, EDI, ECX: 67), XLAT (EBX + AL: 67), MASKMOVQ/MASKMOVDQU (EDI: 67, override applies), and the register-addressed destinations of newer instructions such as MOVDIR64B (address size decides the register width).
- **Instruction pointer.** There are no RIP-relative accesses in the guest. Return addresses, branch targets and any other EIP value are guest addresses known at translation time, never host addresses.

**Register operands**

- **ESP as a register operand** (ModRM `reg`, ModRM `rm` with mod = 11b, or the register in the opcode, as in 50+r, 58+r, 90+r, B8+r, 0F C8+r) needs REX.R or REX.B to name the high register.
- **AH, CH, DH, BH** cannot appear in an instruction that has any REX prefix. With REX those encodings name SPL, BPL, SIL and DIL. If an instruction needs REX (for ESP, or a scratch register for an address) and also names one of AH..BH, move the address into a low register first. That register must be saved and restored, and described for the fault mapper (3.7). Forms such as `movzx sp, ch` and byte operations on `[esp+x]` run into this.
- **The scratch registers** are high registers, so instructions that use them carry REX as well.

**VEX and EVEX** need their own field rewriting (5.11).

Sources:
- Intel SDM Vol. 1 §3.3.7 (address calculations in 64-bit mode; 67 gives 32-bit addresses), §3.4.1.1 (byte registers with REX)
- Intel SDM Vol. 2A §2.2.1.2 (REX fields), §2.2.1.6 (RIP-relative addressing and the SIB form without base)
- Intel SDM Vol. 2A §2.1.5 Table 2-1 (16-bit addressing forms)
- Intel SDM, LEA page: no flags affected; with 32-bit operand size in 64-bit mode the effective address is truncated to 32 bits (Vol. 2A, LEA, Table 3-58 "64-bit Mode LEA Operation with Address and Operand Size Attributes", printed as Table 1-52 at :62829 in the text; "Flags Affected: None")

## 5.5 Branches

- **Relative jumps and calls** (Jcc, JMP, CALL, LOOPcc, JECXZ). The target is the guest address of the next instruction plus the displacement, wrapped to 32 bits. With operand size 16 (66 prefix) the new EIP is masked to 16 bits.
- **CALL** pushes the 32-bit guest return address onto the guest stack (5.6), then transfers. If the push faults, the guest sees the fault at the CALL with nothing changed.
- **Indirect CALL and JMP** (FF /2, FF /4) read a 32-bit target, from a register or from memory with the rewritten address. In 64-bit mode the hardware forms read 64 bits, so they are never copied.
- **RET** pops 32 bits; RET Iw then adds Iw to ESP. RET is an indirect branch for the lookup.
- **Conditional branches** test the guest flags, which are the host RFLAGS (3.6), so the host's own Jcc does the test.
- **LOOP** with 67 counts in ECX. A host LOOP or JECXZ only has an 8-bit displacement, so it can only reach nearby host code, such as an exit stub of the same block.
- **XBEGIN** names a fallback address and is a branch as well (5.8).
- **Far forms** belong to G (5.7).

Sources:
- Intel SDM Vol. 2A/2B instruction pages: Jcc, JMP, CALL, RET, LOOP/LOOPcc, JrCXZ (operand-size 16 masks EIP; count register by address size)

## 5.6 Stack instructions

The guest stack pointer is 32 bits and wraps at 4 GB. Each guest stack slot is 4 bytes, or 2 with a 66 prefix. Host PUSH and POP work on 8 bytes and RSP, so none of these instructions is copied.

- **PUSH** (register, immediate, memory, segment): compute ESP - 4 (wrapped), store the value there, then set ESP. Storing before setting ESP means a fault leaves ESP unchanged. PUSH ESP stores the old ESP. PUSH with a memory operand based on ESP computes its address from the old ESP.
- **POP**: reads 32 bits at ESP and adds 4 to ESP. POP ESP leaves the loaded value in ESP. POP to memory with an ESP-based address uses ESP after the increment to compute that address. If the store to a memory destination faults, ESP must still hold its old value, as on hardware (3.7). So the guest-visible ESP may change only after the store has succeeded, or the fault mapper must undo the change.
- **PUSHA/POPA**: eight slots in the fixed order EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI. PUSHA stores the old ESP in its slot. POPA ignores its ESP slot and sets ESP + 32 at the end. Stores (PUSHA) are done before ESP changes. If one of POPA's loads faults, match the reference CPU for which registers have changed.
- **ENTER Iw, L**: push EBP, then for L > 0 copy L - 1 frame pointers from the old frame and push the new frame pointer, then set EBP and subtract Iw. Which of its stores a faulting ENTER has already made is not documented: match the reference CPU.
- **LEAVE**: ESP = EBP, then POP EBP.
- **PUSHF/POPF**: see 5.8.

Sources:
- Intel SDM Vol. 2B instruction pages: PUSH, POP, PUSHA/PUSHAD, POPA/POPAD, ENTER, LEAVE
- Intel SDM, POP page: "computes the effective address of the operand after it increments the ESP register" (:83313 in the text)

## 5.7 Segments and far transfers

The guest's segment registers are not the host's. The translator keeps the guest's selector values (the CPU area's `SegCs`, `SegDs`, `SegEs`, `SegFs`, `SegGs`, `SegSs`) and the FS base. All guest segments other than FS are flat.

- **Reading a segment register** (MOV r/m, Sreg; PUSH Sreg) gives the guest's selector value. With a 32-bit register destination the upper 16 bits are zero; to memory, 16 bits are written.
- **Loading a segment register** (MOV Sreg, POP Sreg, LDS/LES/LFS/LGS/LSS): accept a value equal to the guest's current selector for that register, or the flat data selector for DS, ES, SS and GS. A null selector (0-3) may also be loaded into DS, ES, FS and GS: the load succeeds, and a later memory access through that register raises #GP without accessing memory, which Wine reports as an access violation. Anything else would need a descriptor table that does not exist on OpenBSD. Raise the exception that Wine with wow64cpu on Linux raises for the same instruction, so behaviour matches there. A load of FS with the TEB selector leaves the FS base unchanged.
- **Far CALL/JMP/RET and IRET**: if the target CS equals the guest's code selector value, they act as near transfers that also push or pop the CS slot (and EFLAGS for IRET). Any other selector raises an exception. That includes the 64-bit code selector: "Heaven's Gate" code, which switches a 32-bit Windows process into 64-bit mode by a far transfer, cannot work through a translator unless it is emulated specially.
- **Descriptor questions** (LAR, LSL, VERR, VERW) about the guest's selectors must be answered for the guest's flat segments, not by the host CPU. Host GDT entries do not match guest selector values.
- **SGDT, SIDT, SLDT, STR, SMSW** are user-mode instructions unless UMIP is on. OpenBSD turns UMIP on where the CPU has it, so the host instruction then raises #GP. In 64-bit mode SGDT and SIDT also store 10 bytes instead of 6, overrunning the guest's buffer. Never copy them: emulate them with fixed values, or raise the exception.
- **The value of CS** that 32-bit code sees is Wine's 32-bit code selector, which is 0 on OpenBSD. A program that compares CS with a constant (0x23 on Windows) finds a different value. That comes from Wine's setup, not from the translator.

Sources:
- `dlls/ntdll/unix/signal_x86_64.c:2915-2935` (initial guest selectors), `:1274-1278` (DS/ES/GS forced flat, FS to Wine's value)
- Intel SDM Vol. 2B SGDT page ("In 64-bit mode, the operand size is fixed at 8+2 bytes", :94478 in the text); Vol. 3A §2.5 (CR4.UMIP)
- Intel SDM Vol. 2B MOV page: "A NULL segment selector (values 0000-0003) can be loaded into the DS, ES, FS, and GS registers without causing a protection exception" (:65753 in the text); `dlls/ntdll/unix/signal_x86_64.c:2300-2313` (a #GP with error code 0 that is not a privileged instruction becomes an access violation)
- OpenBSD `sys/arch/amd64/amd64/cpu.c:806-807` (UMIP enabled when present)

## 5.8 Helpers: instructions without a 64-bit form

- **DAA, DAS, AAA, AAS**: the manual leaves some flags undefined (OF for all four; SF, ZF and PF for AAA and AAS). Real CPUs set them in a fixed way: measure the reference CPU over all inputs, which are few, and match it.
- **AAM Ib**: AH = AL / imm, AL = AL mod imm; imm 0 raises #DE. SF, ZF and PF follow the result in AL; OF, AF and CF are undefined in the manual: take them from the reference CPU.
- **AAD Ib**: AL = AL + AH × imm (8 bits), AH = 0. SF, ZF and PF follow AL; OF, AF and CF are undefined in the manual: take them from the reference CPU.
- **SALC**: AL = FFh if CF is set, else 00h. No flags change.
- **BOUND**: compare the signed index with the two bounds in memory; out of range raises #BR (interrupt 5), a fault.
- **INTO**: if OF is set, raise the overflow trap (interrupt 4), with EIP after the instruction.
- **ARPL**: adjust the RPL field of a selector, ZF reports whether it changed. Rare in Windows programs, but its bytes are MOVSXD in 64-bit mode, so it must be decoded.
- **PUSHF**: the guest's EFLAGS image = arithmetic flags and DF from the host RFLAGS, plus the system flags kept by the translator (TF, AC, ID; IF reads 1, IOPL 0). VM and RF are pushed as 0.
- **POPF**: arithmetic flags and DF go to the host RFLAGS. TF, AC and ID go to the translator's state and do not reach the host RFLAGS. User mode cannot change IOPL or IF. Setting TF starts single-stepping after the next instruction (3.6, 4.4; when exactly the trap comes: pitfall 46).
- **DF and C code.** The Windows x64 convention requires DF = 0 at calls. The guest may have set it with STD. Save it and clear it before any C helper or Wine call; Wine call returns restore it from the CPU area's `EFlags`. AC and TF must likewise not leak into C code.
- **CPUID**: answer through the host CPU, but hide features the translator cannot handle (for example AVX-512, if EVEX is not supported) and features that must not be used from translated code (PKU: OpenBSD uses protection keys for execute-only memory, and a guest WRPKRU would change that). The answers must agree with `BTCpuIsProcessorFeaturePresent`.
- **Transactional memory** (XBEGIN, XEND, XTEST, XABORT): a transaction may abort for many reasons, so programs must have a fallback path. The simplest correct emulation: XBEGIN aborts at once with status 0 and goes to the fallback, XTEST reports "not in a transaction", XEND outside a transaction raises #GP. Or hide RTM in CPUID. XBEGIN with a 66 prefix does not truncate its fallback address to 16 bits, unlike a near jump.

Sources:
- Intel SDM Vol. 2A/2B instruction pages: DAA, DAS, AAA, AAS, AAM, AAD, BOUND, INTO, ARPL, PUSHF, POPF, CPUID, XBEGIN, XEND, XTEST, XABORT; Vol. 2D Table A-2 (D6 SALC)
- Intel SDM Vol. 3A §2.3 (EFLAGS system flags)
- Windows x64 calling convention (DF clear at calls): public knowledge
- OpenBSD `sys/arch/amd64/amd64/pmap.c:239-240,687-708` (execute-only pages through PKU key 1)
- Intel SDM Vol. 1 §17.2.2, §17.3.9 ("A transactional execution may abort for many reasons", :22932 in the text); Vol. 2D XBEGIN page (the 16-bit form does not truncate the fallback address, :137839-137840)

## 5.9 Exceptions the guest raises on purpose

| Instruction | Guest event | Report through `Wow64RaiseException` | Guest EIP |
|---|---|---|---|
| INT3 (CC) | breakpoint | 3 | after the instruction (wow64 subtracts 1, 2.4) |
| INT1 (F1) | debug trap | 1 | after |
| INTO (CE), OF set | overflow | 4 | after |
| BOUND out of range | bound range | 5 | at the instruction |
| INT 3 (CD 03) | breakpoint (the host's only user gate) | 3 | after |
| INT n (CD), n ≠ 3 | protection fault on the host, error code = n × 8 + 2 | what Wine's Unix handler makes of that fault (see below the table); never n itself for the other vectors | at the instruction (0x2d: wow64 adds 3) |
| UD2, UD0, UD1, class U | invalid opcode | 6 | at the instruction |
| HLT, CLI, STI, IN, OUT, INS, OUTS, privileged 0F opcodes | protection fault | 0x0d (privileged instruction) | at the instruction |
| DIV, IDIV | divide error | the host raises it in the copied instruction | at the instruction |
| AAM 0 | divide error | 0 | at the instruction |

For `INT n` with n other than 3, wow64cpu runs the instruction natively, the host raises a protection fault whose error code names the vector, and Wine's Unix handler decides the exception. To match it:

- 0x29 (fast fail) and 0x2d (debug service): report 0x29 or 0x2d; `Wow64RaiseException` builds the same records.
- 0x2c: Wine raises `STATUS_ASSERTION_FAILURE`. `Wow64RaiseException` has no entry for 0x2c, so prepare that record and pass -1.
- 0x2e from 32-bit code: Wine raises an illegal-instruction exception; report 6.
- Every other vector: Wine raises an access violation with `0xffffffffffffffff` as the address. Reporting n would be wrong for 0, 1, 4, 5, 6, 9, 0xc and 0xd, which `Wow64RaiseException` turns into their own exceptions (divide, single step, overflow, bounds, invalid opcode, FP, stack, privileged instruction). Report a vector without an entry (its default is an access violation with `0xffffffff` as the address), or prepare the record and pass -1.

INTO and BOUND can be raised by planting a host UD2 with a fix-up, with `BTCpuResetToConsistentState` rewriting the exception code. Calling `Wow64RaiseException` from the dispatcher also works (4.7).

Copying INT n into the cache unchanged does not work (pitfall 44). Plant a UD2 instead that keeps the vector in its fault map, and have `BTCpuResetToConsistentState` raise the records above, the fast fail as a last-chance exception, as Wine's handler and `Wow64RaiseException` both do. A test program that shows a vectored handler what each vector raises can be compared with a wow64cpu build (8.5); older Wine versions differ for some vectors.

The i386 reference differs for some INT n: OpenBSD/i386 has a user gate for vector 4, so `int 4` acts like INTO there. Decide which behaviour to follow, and record it as a known difference from the reference.

Sources:
- `dlls/wow64/syscall.c:1632-1716` (0x29 with `first_chance` false at :1687-1693)
- `dlls/ntdll/unix/signal_x86_64.c:2300-2313` (a protection fault with error code bits 0-2 = 2 goes to `handle_interrupt`, otherwise an access violation), `:1887-1941` (`handle_interrupt`: 0x29, 0x2c, 0x2d, 0x2e); the OpenBSD fork has the same code (`handle_interrupt` at fork `dlls/ntdll/unix/signal_x86_64.c:1980`, the protection-fault case at :2418-2430)
- Intel SDM Vol. 3A §7.5 Table 7-1, §7.15 (exception and interrupt reference)
- OpenBSD `sys/arch/amd64/amd64/machdep.c:1888-1893` (only vector 3 is a user gate on amd64)
- OpenBSD `sys/arch/i386/i386/machdep.c:3139` (vector 4 is a user gate on i386)

## 5.10 Two-byte opcode map (0F xx)

| Opcode | Instruction | Class | Notes |
|---|---|---|---|
| 0F 00 /0, /1 | SLDT, STR | G | UMIP (5.7). |
| 0F 00 /2, /3 | LLDT, LTR | X | privileged |
| 0F 00 /4, /5 | VERR, VERW | G | |
| 0F 01 /0, /1 (memory) | SGDT, SIDT | G | 10 bytes in 64-bit mode (5.7). |
| 0F 01 /2, /3, /6, /7 (memory) | LGDT, LIDT, LMSW, INVLPG | X | privileged |
| 0F 01 /4 | SMSW | G | UMIP. |
| 0F 01 register forms | VMX calls, MONITOR/MWAIT, CLAC/STAC, XSETBV, SWAPGS (o64), ENCLS/ENCLU, SERIALIZE, ... | X or U | Only XGETBV (D0) and RDTSCP (F9) are plain C. XEND (D5) and XTEST (D6) are H. RDPKRU (EE) and WRPKRU (EF) are U (5.8). |
| 0F 02, 0F 03 | LAR, LSL | G | |
| 0F 05 | SYSCALL | U | o64 (and #UD in 32-bit mode on Intel). Never copy: in 64-bit mode it is a real OpenBSD system call, and OpenBSD kills a process whose system call does not come from a registered libc location. |
| 0F 06 | CLTS | X | privileged |
| 0F 07 | SYSRET | U | o64 |
| 0F 08, 0F 09 | INVD, WBINVD | X | privileged |
| 0F 0B | UD2 | X | invalid opcode |
| 0F 0D | PREFETCH/PREFETCHW | C | |
| 0F 0E, 0F 0F | FEMMS, 3DNow! | U | AMD only, gone from current CPUs. |
| 0F 10-17 | SSE moves (MOVUPS, MOVSS, MOVLPS, UNPCKLPS, MOVHPS, ...) | F | |
| 0F 18-1F | prefetch hints, hint NOPs, MPX BND (as NOP), CET (ENDBR32, RDSSP as NOP) | C | ENDBR32 is a NOP in 64-bit mode. It can be dropped. |
| 0F 20-23 | MOV to/from CR and DR | X | privileged |
| 0F 28-2F | SSE (MOVAPS, CVT*, MOVNTPS, UCOMISS, COMISS) | F | |
| 0F 30, 0F 32 | WRMSR, RDMSR | X | privileged |
| 0F 31 | RDTSC | C | |
| 0F 33 | RDPMC | C | The host decides; it faults where not allowed. |
| 0F 34, 0F 35 | SYSENTER, SYSEXIT | X | Never copy. SYSENTER is valid in 64-bit mode on Intel CPUs. |
| 0F 37 | GETSEC | U | |
| 0F 38, 0F 3A | three-byte escapes | E | 5.11 |
| 0F 40-4F | CMOVcc | C | |
| 0F 50-7F | SSE and MMX (incl. 0F 77 EMMS) | F | 0F 78/79 without prefix are VMREAD/VMWRITE (X). |
| 0F 80-8F | Jcc rel32 | B | f64 |
| 0F 90-9F | SETcc | C | Byte registers: AH..BH rule (5.4). |
| 0F A0, A1, A8, A9 | PUSH FS, POP FS, PUSH GS, POP GS | G + S | d64 |
| 0F A2 | CPUID | H | 5.8 |
| 0F A3, AB, B3, BB | BT, BTS, BTR, BTC Ev,Gv | C | With a memory operand the register bit offset is signed and can reach far beyond the operand. Check the reference for how the final address wraps. LOCK is allowed on BTS, BTR and BTC. |
| 0F A4, A5, AC, AD | SHLD, SHRD | C | |
| 0F A6, A7 | - | U | |
| 0F AA | RSM | U | |
| 0F AE (memory) | FXSAVE, FXRSTOR, LDMXCSR, STMXCSR, XSAVE, XRSTOR, XSAVEOPT, CLFLUSH (66: CLFLUSHOPT, CLWB) | F | 5.11 |
| 0F AE (register) | LFENCE, MFENCE, SFENCE | C | F3 0F AE /0-/3 (RDFSBASE, RDGSBASE, WRFSBASE, WRGSBASE) are U: invalid in 32-bit mode, and in 64-bit mode they read or change libc's FS base. Other register forms: check the Group 15 table and default to U. |
| 0F AF | IMUL Gv,Ev | C | |
| 0F B0, B1 | CMPXCHG | C | |
| 0F B2, B4, B5 | LSS, LFS, LGS | G | |
| 0F B6, B7, BE, BF | MOVZX, MOVSX | C | |
| 0F B8 | F3: POPCNT | C | Without F3: JMPE (U). |
| 0F B9 | UD1 | X | invalid opcode |
| 0F BA | Group 8: BT, BTS, BTR, BTC Ev,Ib | C | |
| 0F BC, BD | BSF, BSR (F3: TZCNT, LZCNT) | C | |
| 0F C0, C1 | XADD | C | |
| 0F C2, C4-C6 | CMPPS, PINSRW, PEXTRW, SHUFPS | F | |
| 0F C3 | MOVNTI | C | |
| 0F C7 /1 | CMPXCHG8B | C | |
| 0F C7 /3, /5 (memory) | XRSTORS, XSAVES | X | privileged |
| 0F C7 /4 (memory) | XSAVEC | F | |
| 0F C7 /6, /7 (memory) | VMPTRLD, VMCLEAR, VMXON, VMPTRST | X | |
| 0F C7 /6, /7 (register) | RDRAND, RDSEED; F3 /7 RDPID | C | |
| 0F C8-CF | BSWAP r32 | C | CC (ESP) needs the ESP rewrite. |
| 0F D0-FE | SSE and MMX | F | |
| 0F FF | UD0 | X | invalid opcode |

Sources:
- Intel SDM Vol. 2D Table A-3 (two-byte map: SYSCALL and SYSRET o64, 0F 80-8F f64, 0F A0/A1/A8/A9 d64), Table A-6 (Groups 6, 7, 8, 9, 15)
- Intel SDM Vol. 2 instruction pages: SYSCALL, SYSENTER, RDFSBASE/RDGSBASE, WRFSBASE/WRGSBASE, ENDBR32, BT/BTS/BTR/BTC, RDPKRU/WRPKRU
- OpenBSD `sys/sys/syscall_mi.h:55-112` (`pin_check`: a system call from an unregistered address kills the process)
- OpenBSD `sys/arch/amd64/amd64/pmap.c:687-708`, `cpu.c:806-807`

## 5.11 Other maps and encodings, as classes

**Three-byte maps (0F 38, 0F 3A) without VEX.** SSSE3, SSE4, AES-NI, SHA, PCLMULQDQ, CRC32, MOVBE, ADCX/ADOX: class F or C, with the operand rewriting of 5.4. Exceptions:

- 66 0F 38 80-82 (INVEPT, INVVPID, INVPCID): X, privileged;
- 0F 38 F5/F6 shadow-stack writes (WRUSS, WRSS): U;
- 66 0F 38 F8 MOVDIR64B and F2/F3 0F 38 F8 ENQCMD(S): their destination address is held in a register, and its width follows the address size;
- anything not in Table A-4 or A-5: U.

**VEX (C4/C5 in 32-bit mode with mod = 11b).** Copy, with these field changes:

- In 32-bit mode the R̄ and X̄ bits are always 1 (that is how VEX is told apart from LES/LDS). B̄ is ignored. In the 3-byte form the top bit of vvvv is ignored. When the instruction runs in 64-bit mode all of them count. So B̄ and the top bit of vvvv must be set to the "registers 0-7" value, whatever the guest encoded.
- W: for the general-purpose-register forms (VMOVD/VMOVQ with a GPR, VPINSRD/VPEXTRD, VCVTSI2SS/SD, VCVT(T)SS/SD2SI, and the BMI1/BMI2 instructions such as ANDN, BEXTR, BZHI, MULX, PDEP, PEXT, RORX, SARX, SHLX, SHRX), W1 selects 64-bit operands in 64-bit mode but is ignored in 32-bit mode. Clear W for these. For vector-only instructions W has the same meaning in both modes (or is an opcode extension); keep it.
- ESP or a scratch register in an address, or ESP in vvvv for the GPR forms, needs B̄, X̄ or the vvvv top bit. The 2-byte form (C5) has no B̄ or X̄, so convert it to the 3-byte form.
- VSIB (gathers): the index is a vector register. Check the gather pages for how the address size applies to each element's address, and test on the reference.

**EVEX (62 in 32-bit mode with mod = 11b).** In 32-bit mode only eight vector registers and the 3-bit register fields exist (SDM Table 2-34). The extension bits (R̄', B̄, X̄, V̄') must be set to the "low eight registers" values when the instruction is copied into 64-bit mode, and W treated as for VEX. If the translator does not handle EVEX, hide AVX-512 in CPUID and treat 62 with mod = 11b as U.

**x87 (D8-DF).** Copy with operand rewriting. The x87 state stays in the hardware (3.2). Two details:

- The x87 instruction and data pointers (FIP/FCS, FDP/FDS) that FNSTENV, FNSAVE, FXSAVE and XSAVE store are host values: FIP holds the low 32 bits of the host RIP, and FCS the host code selector, or 0 on CPUs that report CPUID.07H.00H:EBX[13] = 1 (those store FCS and FDS as 0 in every mode). In 64-bit mode without REX.W these instructions use the same 32-bit layouts as in 32-bit mode, so only the values are wrong, not the layout. A guest that reads them (FP exception handlers, debuggers) needs them rewritten. Wine's 32-bit context also copies FP state from the hardware, so `FloatSave.ErrorOffset` in a guest exception context holds the host value unless the CPU DLL fixes it.
- x87 exceptions are reported late: at the next waiting x87 instruction or FWAIT, as #MF. The host raises it in the translation of that later guest instruction, which is also where hardware would raise it, so the fault map gives the right guest EIP.

**MMX.** Copy. MMX registers alias the x87 registers; both stay in the hardware.

**SSE, AVX.** Copy. MXCSR belongs to the guest. SSE exceptions (#XM) are precise.

**FXSAVE/XSAVE family.** Copy, except XSAVES/XRSTORS (privileged) and the 64-bit forms with REX.W, which the guest cannot encode. The pointer fields are host values, as for x87 above.

Sources:
- Intel SDM Vol. 2D Tables A-4 and A-5 (three-byte maps)
- Intel SDM Vol. 2A §2.3.5.2-§2.3.5.6 (VEX R, X, B, W, vvvv in 32-bit mode; :34160-34200 in the text), instruction pages of ANDN, BEXTR, BZHI, MULX, PDEP, PEXT, RORX, SARX/SHLX/SHRX ("VEX.W1 is ignored in non-64-bit modes")
- Intel SDM Vol. 2A §2.7.1 Table 2-32 (EVEX fields), §2.7.2 Table 2-34 (EVEX register specifiers in 32-bit mode)
- Intel SDM Vol. 1 §8.1.8 (x87 instruction and data pointers), Vol. 2A FXSAVE page (layouts with and without REX.W, Table 3-48 in the text's numbering)
- `dlls/ntdll/unix/signal_x86_64.c:1318-1420` (`get_thread_wow64_context` fills `FloatSave` from the frame's xsave)
