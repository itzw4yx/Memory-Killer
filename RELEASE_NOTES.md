# Memory Killer v0.14.0

## Changes
- Apps with an audio session (such as Spotify) are no longer trimmed, to prevent crackling
- Blacklisted apps are never trimmed
- Automatic cleaning is gentle: background apps one at a time, plus low-priority standby memory
- The window in front is left alone during automatic cleaning

## Known limitations
- Not tested on a wide range of systems
- No guarantee of stutter-free gaming
- Gentle cleaning frees less memory than the manual button
- Unsigned, 64-bit Windows 10 and 11 only

## SHA-256
- MemoryKiller-Setup.exe: `8e240625131e4ac61f64d30b3a5bb331286b20a277a89f3da8d86ac905ebb828`
- MemoryKiller.exe: `2a1fd99fe32e065e5457b17134221613fff50541d337b654e9c471e3bb2c09e3`
