#!/bin/bash
# Cross-compiles MachoLike.exe on Linux (this is how the official builds are made).
#
# Needs:
#   - mingw-w64 (Ubuntu: sudo apt install g++-mingw-w64-x86-64 binutils-mingw-w64-x86-64)
#   - the MSYS2 MINGW64 headers and libraries (newer Windows SDK headers than Ubuntu ships).
#     Extract the MSYS2 packages mingw-w64-x86_64-headers-git and mingw-w64-x86_64-crt-git
#     and point MINGW_ROOT at the folder that contains include/ and lib/.
#
# Usage:  MINGW_ROOT=/path/to/msys64/mingw64 ./build/build-linux.sh
# Output: MachoLike.exe in the repository root.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
M="${MINGW_ROOT:?set MINGW_ROOT to your msys64/mingw64 folder}"
x86_64-w64-mingw32-gcc -c -isystem "$M/include" "$HERE/shim/pkey.c" -o "$HERE/shim/pkey.o"
cd "$ROOT/src"
x86_64-w64-mingw32-windres -I"$M/include" icona.rc -O coff -o icona.o
x86_64-w64-mingw32-g++ -O2 -std=gnu++20 -Wall -municode -mwindows \
  -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DNTDDI_VERSION=0x0A00000C \
  -isystem "$M/include" -idirafter "$HERE/shim/include" -B "$M/lib/" -L "$M/lib" \
  fluidwin.cpp icona.o "$HERE/shim/pkey.o" -o "$ROOT/MachoLike.exe" \
  -ld3d11 -ldxgi -ldcomp -ld3dcompiler -ld2d1 -ldwrite -ldwmapi -luser32 -lgdi32 -lshell32 -lole32 -loleaut32 -lversion \
  -lpropsys -luuid -liphlpapi -lwindowscodecs -lruntimeobject -lpowrprof -lshlwapi -lshcore -lsetupapi -lwinmm -ldxva2 \
  -lwinhttp -lcomdlg32 -lbcrypt -static
echo "MachoLike.exe ready"
