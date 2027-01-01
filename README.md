# Convert Referenced x86 DLL (cref86cpu.dll)

A drop-in replacement for Wine's wow64cpu.dll that converts x86 code into amd64 using a JIT approach.

## About

The main goal of the project is to allow Wine on OpenBSD to run x86 code via WoW64. This uses the same interface as ARM64's xtajit.dll or FreeBSD's wow64cpu.dll. Since OpenBSD cannot switch into x86 mode, the wow64cpu.dll replacement has to do an extra step of converting all x86 instructions and memory addressing into amd64.

The work is based on LLM investigations into the feasibility of this approach. Documentation is provided with extensive references to openly available sources. Documentation contains no reference to closed-source code, and the entire reasoning was checked by a separate model for the existence of any non-open or non-publicly available sources. The Intel SDM is public and can be used as a source of information.

While some might say this does not mean that it is free from closed-source reasoning, this is as close as we can get with a project of this complexity.

As of December 2026, there are no known WoW64 CPU DLLs, open or closed, that translate x86 to amd64. Other systems may run x86 code directly, so no one needed that.

There are x86-to-amd64 converters and VMs that do something close, like DynamoRIO or QEMU; however, this implementation is from scratch. Attribution is given where concepts from other sources are used. See *Design acknowledgments* -> *Note*

## Status

`cmd /c ver` runs to completion. 
`ra95.exe` fails due to library unload - translated block are not invalidated when memory is freed, so jumps to new memory has stale translated code and it crashes.

## Requirements

Operating System: OpenBSD running the latest Wine.

The library can be run on any amd64 Wine and doesn't have to be on OpenBSD, but this is not guaranteed.

## Building

This DLL requires the llvm package to build.

To build, run `make`.

## Usage

This assumes you have built Wine with i386 and amd64 platforms supported.

Export $WINEPREFIX as the path of your Wine prefix.

### 1. With wow64cpu disabled, set cref86cpu.dll as the WoW64 library in the Windows registry
**This needs to be the first command in the newly built prefix**

`WINEDLLOVERRIDES=wow64cpu= wine reg add 'HKLM\Software\Microsoft\Wow64\x86' /ve /d cref86cpu.dll /f`

### 2. Drop the DLL into the prefix's System32 folder
`cp cref86cpu.dll "$WINEPREFIX/drive_c/windows/system32/"`

### 3. Run the 32-bit setup again, but now via the new library
`WINEBOOTSTRAPMODE=1 wine wineboot -u`

### 4. Enjoy 32 bits on an OS that supports only 64-bit code
`wine 'C:\windows\syswow64\cmd.exe' /c ver`

## Documentation

`docs/` is LLM-generated documentation of the investigation with changes. Do not update it without a good reason. If you update it, it is assumed you are OK with it being considered on the same terms as LLM-generated documentation.

## Contributing

This repo is closed for contributions for now. This will change.

## License

As this library extensively uses Wine logic and may contain code from Wine and OpenBSD, it is licensed under LGPL v2.1 or later.
The `docs/` folder has no license claimed, as it is LLM-generated. Use the information there at your own risk.

## LLM usage

As this repository has used LLM to generate docs, it is not expected that code contributions will be free of LLM.
It is still highly suggested that you do not commit code written by an LLM.

To commit code with an LLM it has to match the following criteria, and the person that submits PR is assumed responsible for following the below:
1. Under no circumstance LLM should be creating PRs, pushing commits and responding to comments by itself. All interactions between accounts on this repository has to be completely driven by human text. Translation tools are an exception, but be sure to request LLM to do a direct translation instead of rewording.
2. Commit messages and comments in code have to be written without use of LLM.
3. Committed code has to be licensable under LGPL or more permissible license (MIT, 3BSD, CC0). Proof of this is ultimately on the author of the PR/Commit.

Suggestions regarding LLM usage:
1. Instead of copy-pasting LLM code, generate documentation, learn from it, and then write your own code.
2. Use local LLM models where possible.
3. Request LLM models to cite their sources to ensure that all documentation is openly available, and all code it has used is either newly generated code or can be referenced to LGPL or more permissible code source.
4. Do not assume that if LLM can't find how it has inferred code that it is all good. It might be trained on closed source data. In cases like this, always err on the side of caution.

## Design acknowledgments

This project is an original implementation. All source code here was written from scratch for this project; no source code was copied, translated, or derived from the projects below. However, the design of several core mechanisms follows published implementations, studied to understand the problem space, and I wish to credit them:

### QEMU / QEMU TCG (GPL)
The translation-block model: block translation ending at guest branches, exit stubs, direct-block linking by patching a jmp rel32 in place, and a direct-mapped lookup cache keyed on guest pc.
https://gitlab.com/qemu-project/qemu — see accel/tcg/, include/exec/exec-all.h (TranslationBlock, tb_add_jump, tb_set_jmp_target).

### DynamoRIO (BSD-3-Clause)
The self-identifying slow path : exit stubs use, site in a register for the dispatcher.
https://github.com/DynamoRIO/dynamorio - see core/arch/x86/emit_utils.c, core/link.h, core/link.c

The indirect branch lookup (IBL) : an in-cache hash-table lookup keyed on the branch target, per-target check stubs validating the full guest address, and miss-driven table population from the dispatcher. The "IBL" naming follows theirs.
https://github.com/DynamoRIO/dynamorio — see core/arch/x86/emit_utils.c, core/fragment.h.

### Note
These projects' licenses do not apply to this codebase, since only ideas and architectural patterns were used, not code. Any future verbatim or translated excerpts will carry their respective notices inline and be listed in THIRD-PARTY-NOTICES.
