#!/bin/sh
# Cross build on Linux (MinGW-w64 + NSIS)
set -e
cd "$(dirname "$0")"
x86_64-w64-mingw32-windres app.rc -O coff -o app.res
x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -static -mwindows -Wall -Wno-unknown-pragmas -Wno-missing-field-initializers memkiller.cpp app.res -o MemoryKiller.exe -lgdiplus -ldwmapi -lshell32 -lgdi32 -ladvapi32 -lcomdlg32 -lole32 -loleaut32 -ltaskschd -luuid -lmsimg32
makensis -V2 -INPUTCHARSET UTF8 installer.nsi
rm app.res
