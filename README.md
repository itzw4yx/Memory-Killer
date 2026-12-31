<p align="center"><img src="logo.png" alt="Memory Killer logo" width="128"></p>
<h1 align="center">Memory Killer</h1>
<p align="center">A small, clean RAM cleaning tool for Windows, inspired by Mem Reduct and ISLC, written in C++.</p>
<p align="center"><b>Version 0.16.0</b></p>

## Features

- **Status tab (Durum):** color-changing RAM ring, live graph (drawn only while the window is in front), standby and free memory readings
- **Audio safe:** apps playing sound, `audiodg.exe` and blacklisted apps are never trimmed; while audio plays only program memory and the low-priority standby list are cleaned
- **Game detection:** full screen detection, your own game list and a blacklist (no size limit, scrollable; right-click an entry to edit it)
- **Cleaning tab:** program memory, standby cache, system cache and advanced cleaning
- **Automatic cleaning:** by usage percentage (30–95%) or time interval, with an optional Windows notification while in the tray (off by default)
- **Close and minimize:** the X button saves and exits at once; minimize sends the app to the tray
- **Game mode:** while a full screen game is running, only low-priority standby memory is cleared
- **ISLC-style cleaning:** based on standby cache and free RAM limits
- **Timer resolution:** optional
- **File cache limit:** optional upper limit for the Windows system file cache, removed when the app closes
- **Game events (all off by default, need Game mode):** clean when a game starts, clean after it exits, run the game at High priority
- **Tray icon:** round, RAM percentage, right-click menu
- **Custom hotkey:** optional, `Ctrl+F1` by default, changed on the Settings tab
- An **i** button next to every cleaning, ISLC, game and hotkey setting explains what it does

| RAM usage | Color |
|---|---|
| Below 40% | Green |
| 40–59% | Yellow |
| 60–79% | Orange |
| 80% and above | Red |

## Installation

1. Run `MemoryKiller-Setup.exe`, or unzip the portable package into a folder you can write to.
2. Run `MemoryKiller.exe`.
3. Approve the administrator prompt.

Requirements: 64-bit Windows 10 or 11 and an administrator account. No service or driver is installed. Settings are saved to `settings.ini` next to the exe.

## Good to know

- The app does not guarantee higher FPS or stutter-free gaming.
- Clearing program memory can cause stutter while programs reload their data.
- On Windows 11, for the timer resolution to affect other programs, you may need to set `GlobalTimerResolutionRequests` (DWORD) = `1` under `HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\kernel` and restart.
- The exe is unsigned, so SmartScreen or your antivirus may show a warning.
- Start with Windows is on the Settings tab. For safety, keep the exe in a protected folder such as Program Files before enabling it.
- The interface is available in 12 languages; including the detailed explanations.

## Building from source

Install MinGW-w64 (`g++` and `windres` in PATH), then run `build.bat`. The NSIS package is built with `makensis installer.nsi`; `build.sh` does both on Linux.
