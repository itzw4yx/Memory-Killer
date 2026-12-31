@echo off
cd /d "%~dp0"
windres app.rc -O coff -o app.res
g++ -std=c++17 -O2 -s -static -mwindows memkiller.cpp app.res -o "MemoryKiller.exe" -lgdiplus -ldwmapi -lshell32 -lgdi32 -ladvapi32 -lcomdlg32 -lole32 -loleaut32 -ltaskschd -luuid -lmsimg32
pause
