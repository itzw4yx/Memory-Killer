@echo off
cd /d "%~dp0"
windres app.rc -O coff -o app.res || exit /b 1
g++ -std=c++17 -O2 -s -static -mwindows memkiller.cpp app.res -o MemoryKiller.exe -lgdiplus -ldwmapi -lshell32 -lgdi32 -ladvapi32 -lcomdlg32 -lole32 -loleaut32 -ltaskschd -luuid -lmsimg32 || exit /b 1
del app.res
powershell -NoProfile -Command "Compress-Archive -Path MemoryKiller.exe -DestinationPath MemoryKiller.zip -Force"
if exist "C:\Program Files (x86)\NSIS\makensis.exe" (
    "C:\Program Files (x86)\NSIS\makensis.exe" -V2 -INPUTCHARSET UTF8 installer.nsi || exit /b 1
) else (
    makensis -V2 -INPUTCHARSET UTF8 installer.nsi || exit /b 1
)