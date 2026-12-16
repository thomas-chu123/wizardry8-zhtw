#!/bin/bash
# Build Wine 11.0's WoW64 module with the WineHQ 60034 Rosetta workaround.
# Inputs: extracted Wine 11.0 source, WineHQ attachment 81767, new output directory.
set -euo pipefail
src=$(cd "${1:?Wine source directory}" && pwd)
fix=$(cd "$(dirname "${2:?WineHQ patch}")" && pwd)/$(basename "$2")
mkdir "${3:?new output directory}"
cd "$3"
cp "$src/dlls/wow64cpu/"{cpu.c,wow64cpu.spec} .
cp "$fix" rosetta.patch
shasum -a 256 -c <<'HASH'
088246b519ef984b06b9278047ac894ede9fdd060e73264ee59aa7815bddd972  cpu.c
1123648a8502735669ab8d96e28b8dbbbc5b42531e1a891a7b7b6692ba72745e  wow64cpu.spec
0903f9a31a61456b5621b0264172c2e612ab25b5427b148cb9099f958835768e  rosetta.patch
HASH
patch -p3 < rosetta.patch
printf 'LIBRARY wow64.dll\nEXPORTS\nWow64SystemServiceEx\n' > wow64.def
cat > ntdll.def <<'IMPORTS'
LIBRARY ntdll.dll
EXPORTS
LdrDisableThreadCalloutsForDll
LdrGetDllHandle
NtProtectVirtualMemory
NtQuerySystemInformation
RtlCaptureContext
RtlFindExportedRoutineByName
RtlIsProcessorFeaturePresent
RtlWow64GetThreadContext
RtlWow64SetThreadContext
_vsnprintf
memcpy
memset
strstr
__wine_dbg_header
__wine_dbg_output
IMPORTS
for lib in ntdll wow64; do
    x86_64-w64-mingw32-dlltool -d "$lib.def" -l "$lib.lib"
done
echo EXPORTS > wow64cpu.def
sed -En 's/^@ stdcall (-norelay )?([_A-Za-z0-9]+)\(.*/\2/p' wow64cpu.spec >> wow64cpu.def
x86_64-w64-mingw32-clang -O2 -fno-stack-protector -fno-builtin -D_MSVCR_VER=0 \
    -D__WINESRC__ -D__WINE_PE_BUILD -D_WIN32_WINNT=0x0a00 \
    -I"$src/include" -I"$src/include/msvcrt" -nostdlib -shared \
    -Wl,--image-base,0x7a400000,--entry,DllMain -o wow64cpu.dll cpu.c wow64cpu.def wow64.lib ntdll.lib
shasum -a 256 wow64cpu.dll
