<div align="center">
 
<img src="hero.gif" alt="Memory Killer: a small, fast RAM cleaner for Windows" width="100%">
 
<br>
 
![Version](https://img.shields.io/badge/version-2.0.0-0a84ff?style=flat-square)
![Platform](https://img.shields.io/badge/Windows-10%20%7C%2011%20(x64)-0078d4?style=flat-square)
![Language](https://img.shields.io/badge/C%2B%2B-native-00599c?style=flat-square&logo=cplusplus&logoColor=white)
![Languages](https://img.shields.io/badge/interface-12%20languages-3ecf70?style=flat-square)
 
A native Win32 memory cleaner inspired by Mem Reduct and ISLC.<br>
No service, no driver, no runtime to install.
 
[Features](#features) · [Installation](#installation) · [Settings](#default-settings) · [Build](#building-from-source) · [Good to know](#good-to-know)
 
</div>
 
---
 
## At a glance
 
<table>
<tr>
<td width="46%" align="center">
<img src="screenshot.png" alt="Memory Killer status tab (Turkish interface)" width="360">
</td>
<td>
 
**Live status.** A RAM ring, a usage graph, and used, standby and free memory readings. The graph is drawn only while the window is in front.
 
**One-click cleaning.** Press **Clean memory** and see how much was freed.
 
**Lives in the tray.** The icon shows the current RAM percentage and has a right-click menu.
 
**Color that means something.** The accent blends smoothly with load:
 
| RAM usage | Color |
| :-- | :-- |
| 35% and below | 🟢 Green |
| around 60% | 🟠 Orange |
| 85% and above | 🔴 Red |
 
</td>
</tr>
</table>
 
## Features
 
<img src="game.gif" alt="Game mode keeps the game's memory and trims background programs" width="100%">
 
### Game mode
 
- Detects full screen games, popular titles (CS2, VALORANT, Fortnite, League of Legends, Apex Legends, GTA V, Roblox, Minecraft) and anything in your own game list.
- Leaves the memory of your games, blacklisted apps and audio apps alone while trimming background programs.
- Keeps both lists unlimited and scrollable. Right-click an entry to edit, move or remove it.
- Optional game events, off by default: clean when a game starts, clean after it exits, run the game at High priority.
 
<img src="guard.gif" alt="Stutter guard clears the standby cache when both limits are passed" width="100%">
 
### Stutter guard
 
- ISLC-style standby cleaning, driven by a standby cache size limit and a free RAM limit.
- Runs automatically while a game is detected, and optionally outside games too.
- Optional timer resolution (500 µs by default when enabled).
 
### Cleaning
 
| Area | What you get |
| :-- | :-- |
| **Targets** | Program memory, standby cache, system cache and advanced targets (modified page list, file cache, registry cache, page combining) |
| **Automatic** | By usage percentage (30–95%) or by time interval (5–240 min) |
| **Audio aware** | Apps playing audio keep their memory, and volume flushing is skipped |
| **Notifications** | Optional Windows notice after an automatic cleaning while in the tray |
| **Cache limit** | Optional cap on the Windows system file cache, removed when the app closes |
| **Hotkey** | Optional and rebindable, <kbd>Ctrl</kbd> + <kbd>F1</kbd> by default |
 
### Built around you
 
- Recommended limits matched to your installed RAM on first run.
- An **i** button explains each cleaning, ISLC, game and hotkey setting, including its performance impact.
- A built-in self-test checks privileges, cleaning steps, the tray icon, the hotkey and settings storage.
- Interface in Türkçe, English, Deutsch, Español, Français, Português, Italiano, Русский, Polski, Nederlands, Indonesia and 中文.
 
## Installation
 
1. Run `MemoryKiller-Setup.exe`, or place the portable `MemoryKiller.exe` in a folder you can write to.
2. Start `MemoryKiller.exe`.
3. Approve the administrator prompt.
 
**Requirements:** 64-bit Windows 10 or 11 and an administrator account. Settings are saved to `settings.ini` next to the exe.
 
## Default settings
 
| Setting | Default |
| :-- | :-- |
| Clean when full | On, at 80% or 85% depending on installed RAM |
| Clean on timer | Off |
| Game mode | On |
| ISLC cleaning outside games | Off |
| Timer resolution | Off |
| File cache limit | Off |
| Custom hotkey | Off |
| Glass effect | On |
 
**Window behavior:** the **X** button saves and exits at once. Minimize sends the app to the tray.
 
## Building from source
 
Install [MinGW-w64](https://www.mingw-w64.org/) with `g++` and `windres` in `PATH`.
 
```bat
:: Windows
build.bat
 
:: Installer (requires NSIS)
makensis installer.nsi
```
 
```bash
# Linux: builds the app and the installer
./build.sh
```
 
## Good to know
 
> [!IMPORTANT]
> Memory Killer does not guarantee higher FPS or stutter-free gaming.
 
- Clearing program memory can cause brief stutter while programs reload their data.
- The exe is unsigned, so SmartScreen or your antivirus may show a warning.
- **Start with Windows** is on the Settings tab. Keep the exe in a protected folder such as Program Files before enabling it.
- On Windows 11, a timer resolution request may need this registry value to affect other programs, followed by a restart:
 
```text
HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\kernel
GlobalTimerResolutionRequests (DWORD) = 1
```
 
