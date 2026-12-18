#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p build dist
zig=${ZIG:-build/tools/ziglang/zig}
MSYS2_ARG_CONV_EXCL=/FO "$zig" rc /FO build/icon.res assets/App.rc
"$zig" c++ -target x86_64-windows-gnu -std=c++17 -Oz -flto -s -Wl,--subsystem,windows -Wall -Wextra \
  src/Windows.cpp build/icon.res -lgdiplus -lgdi32 -lshell32 -luser32 -ladvapi32 -o dist/Kaca-1.4.3-Windows-x64.exe
file dist/Kaca-1.4.3-Windows-x64.exe
