# Memory Killer v0.14.1

## Changes
- While audio is playing, system cache, modified file cache, full standby, modified pages and page combining are skipped to reduce audio stalls
- Only programs that are playing are protected; paused audio apps can be trimmed (Spotify and Discord stay protected)
- Windows audio services are never trimmed
- With no audio playing, no game and an empty blacklist, the manual button empties all working sets in one system call
- Trimming now reaches more service processes

## Known limitations
- Not tested on Windows for this release
- Cleaning frees less while audio is playing
- No guarantee of stutter-free audio or gaming
- Unsigned, 64-bit Windows 10 and 11 only

## SHA-256
- MemoryKiller-Setup.exe: `68a669e201c3dffc946887ba9203be42b5e69113eb6c585da48812a65a6cbd0f`
- MemoryKiller.exe: `6c3dcc68217914d98a87edf1e2c034fd1b6ddd1c02a7c02a2f92965db37df85e`
