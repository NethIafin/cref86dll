# Convert Referenced x86 DLL (cref86cpu.dll)

A drop-in replacement for Wine's wow64cpu.dll that converts x86 code into amd64 using a JIT approach.

## About

The main goal of the project is to allow Wine on OpenBSD to run x86 code via WoW64. This uses the same interface as ARM64's xtajit.dll or FreeBSD's wow64cpu.dll. Since OpenBSD cannot switch into x86 mode, the wow64cpu.dll replacement has to do an extra step of converting all x86 instructions and memory addressing into amd64.

The work is based on LLM investigations into the feasibility of this approach. Documentation is provided with extensive references to openly available sources. Documentation contains no reference to closed-source code, and the entire reasoning was checked by a separate model for the existence of any non-open or non-publicly available sources. The Intel SDM is public and can be used as a source of information.

While some might say this does not mean that it is free from closed-source reasoning, this is as close as we can get with a project of this complexity.

As of December 2026, there are no known WoW64 CPU DLLs, open or closed, that translate x86 to amd64. Other systems may run x86 code directly, so no one needed that. There are x86-to-amd64 converters and VMs that do something close, like DynamoRIO or QEMU. Code or approaches used there are not fully applicable here, so they are not referenced.

## Status

Nothing works yet.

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
