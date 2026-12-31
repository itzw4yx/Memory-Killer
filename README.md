@@ -1,105 +1,49 @@
<p align="center">
  <img src="banner.gif" alt="Memory Killer: a small, clean RAM cleaner for Windows" width="900">
</p>
 
<p align="center">
  <img src="https://img.shields.io/badge/version-0.17.0-6d4aff?style=flat-square" alt="Version 0.17.0">
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-1f5bff?style=flat-square" alt="Windows 10 and 11, 64-bit">
  <img src="https://img.shields.io/badge/C%2B%2B-17-0b9cff?style=flat-square" alt="C++17">
  <img src="https://img.shields.io/badge/languages-12-b23cf0?style=flat-square" alt="12 languages">
</p>
 
<p align="center">
  Inspired by Mem Reduct and ISLC. No service, no driver.
</p>
 
<p align="center">
  <a href="#features">Features</a> &nbsp;•&nbsp;
  <a href="#installation">Installation</a> &nbsp;•&nbsp;
  <a href="#good-to-know">Good to know</a> &nbsp;•&nbsp;
  <a href="#build-from-source">Build</a>
</p>
 
<p align="center"><img src="logo.png" alt="Memory Killer logo" width="128"></p>
<h1 align="center">Memory Killer</h1>
<p align="center">A small, clean RAM cleaning tool for Windows, inspired by Mem Reduct and ISLC, written in C++.</p>
<p align="center"><b>Version 1.0</b></p>

## Features
 
<table>
<tr>
<td width="50%" valign="top">
 
### 📊 Live status
A color-changing RAM ring, a live graph (drawn only while the window is in front), and standby and free memory readings.
 
</td>
<td width="50%" valign="top">
 
### 🧹 Deep cleaning
Program memory, standby cache, system cache and advanced cleaning. Works at full strength while audio plays.
 
</td>
</tr>
<tr>
<td valign="top">
 
### 🎮 Game mode
Detects full screen games, keeps their memory and runs stutter protection. Add your own game list and blacklist.
 
</td>
<td valign="top">
 
### ⚡ Automation
Clean by usage (30–95%), by time interval, or ISLC-style by standby cache and free RAM limits.
 
</td>
</tr>
</table>
 
<details>
<summary><b>All options</b></summary>
<br>
 
- **Game detection:** full screen detection, your own game list and a blacklist with no size limit (right-click an entry to edit it). The detected game and running blacklisted apps keep their program memory.
- **Game events** (off by default, need Game mode): clean when a game starts, clean after it exits, run the game at High priority.
- **Timer resolution:** optional.
- **File cache limit:** optional upper limit for the Windows system file cache, removed when the app closes.
- **Notifications:** optional Windows notification for automatic cleaning while in the tray (off by default).
- **Tray icon:** round, shows the RAM percentage, with a right-click menu.
- **Hotkey:** optional, <kbd>Ctrl</kbd> + <kbd>F1</kbd> by default, changed on the Settings tab.
- **Window:** <b>X</b> saves and exits at once; minimize sends the app to the tray.
- **Built-in help:** an <b>i</b> button explains every cleaning, ISLC, game and hotkey setting.
 
</details>
 
### RAM ring colors
 
| 🟢 Below 40% | 🟡 40–59% | 🟠 60–79% | 🔴 80% and above |
|:---:|:---:|:---:|:---:|
 

- **Status tab (Durum):** color-changing RAM ring, live graph (drawn only while the window is in front), standby and free memory readings
- **Full-strength cleaning:** also while audio plays; only the detected game and running blacklisted apps keep their program memory
- **Game detection:** full screen detection, your own game list and a blacklist (no size limit, scrollable; right-click an entry to edit it)
- **Cleaning tab:** program memory, standby cache, system cache and advanced cleaning
- **Automatic cleaning:** by usage percentage (30–95%) or time interval, with an optional Windows notification while in the tray (off by default)
- **Close and minimize:** the X button saves and exits at once; minimize sends the app to the tray
- **Game mode:** the detected game keeps its memory and stutter protection runs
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
 

1. Run `MemoryKiller-Setup.exe`, or place the portable `MemoryKiller.exe` in a folder you can write to.
2. Run `MemoryKiller.exe`.
3. Approve the administrator prompt.
 
**Requirements:** 64-bit Windows 10 or 11 and an administrator account. Settings are saved to `settings.ini` next to the exe.
 

Requirements: 64-bit Windows 10 or 11 and an administrator account. No service or driver is installed. Settings are saved to `settings.ini` next to the exe.

## Good to know
 
> [!NOTE]
> Memory Killer does not guarantee higher FPS or stutter-free gaming. Clearing program memory can cause stutter while programs reload their data.
 
> [!WARNING]
> The exe is unsigned, so SmartScreen or your antivirus may show a warning.
 
- **Start with Windows** is on the Settings tab. For safety, keep the exe in a protected folder such as Program Files before enabling it.

- The app does not guarantee higher FPS or stutter-free gaming.
- Clearing program memory can cause stutter while programs reload their data.
- On Windows 11, for the timer resolution to affect other programs, you may need to set `GlobalTimerResolutionRequests` (DWORD) = `1` under `HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\kernel` and restart.
 
## Build from source
 
Install MinGW-w64 (`g++` and `windres` in PATH), then:
 
```bat
build.bat
```
 
Build the installer with `makensis installer.nsi`. On Linux, `build.sh` does both.
 
- The exe is unsigned, so SmartScreen or your antivirus may show a warning.
- Start with Windows is on the Settings tab. For safety, keep the exe in a protected folder such as Program Files before enabling it.
- The interface is available in 12 languages; including the detailed explanations.

## Building from source

Install MinGW-w64 (`g++` and `windres` in PATH), then run `build.bat`. The NSIS package is built with `makensis installer.nsi`; `build.sh` does both on Linux.
