#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Run with the Linux CLI, an idle Windows 98 drive C: and LLVM on PATH.
# No Microsoft .NET files are needed.
set -eu
cd "$(dirname "$0")/.."
: "${NEO98_WIN98_ROOT:?Set NEO98_WIN98_ROOT to the Windows directory parent}"
cli=${NEO98_CLI:-build/native-app/neo98-cli}
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
cat > "$scratch/kernel.def" <<'DEF'
LIBRARY KERNEL32.dll
EXPORTS
CreateFileA@28
DeviceIoControl@32
GetLastError@0
CloseHandle@4
ExitProcess@4
DEF
llvm-dlltool -m i386 -k -d "$scratch/kernel.def" -l "$scratch/kernel.lib"
clang --target=i686-pc-windows-msvc -march=pentium -Os -ffreestanding \
    -c tools/ndphlpr_fixture.c -o "$scratch/fixture.obj"
lld-link /entry:mainCRTStartup /subsystem:windows,4.0 /nodefaultlib \
    "/out:$scratch/NDPTEST.EXE" "$scratch/fixture.obj" "$scratch/kernel.lib"
"$cli" --drive-c "$NEO98_WIN98_ROOT" --exe "$scratch/NDPTEST.EXE" --time-limit 10
