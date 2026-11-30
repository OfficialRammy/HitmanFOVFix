# HitmanFOVFix

First-person and inventory FOV fix for **Hitman: Blood Money** (PC), as an ASI plugin.

Blood Money hard-codes a horizontal FOV of **80°** for first person and **50°** for the inventory menu's 3D item view. Both were tuned for 4:3, so on widescreen/ultrawide they crop most of the vertical view. This plugin widens both for your resolution (Hor+, same vertical view as 4:3) or to a FOV you choose.

Nexus Mods page: *(add link)*

## How it works

All changes are made in memory while the game runs; no game files are modified.

- **First person:** the game reads the first-person FOV from a global integer when entering first person. The plugin finds the code that reads it (byte pattern `DB 05 ?? ?? ?? ?? 51 8B CE D9 1C 24 E8 ...`), takes the variable's address from that instruction, checks the value is sane, and writes the new FOV.
- **Inventory:** the inventory menu calls the camera's `SetFOV` with a hard-coded `50.0f`. The plugin places a small hook on `SetFOV` and, only when the call comes from that inventory call site, replaces the value. The inventory code itself is not modified.
- Patterns are searched for up to ~2 minutes after start, because the Steam version's DRM decrypts the game code shortly after launch.
- A log is written to `HitmanFOVFix.log`; `DebugLog = 1` in the ini logs every `SetFOV` call.

Windows APIs used: `VirtualProtect`, `VirtualQuery`, `FlushInstructionCache`, `CreateThread`, `GetPrivateProfile*`, `CreateFileA`/`WriteFile` (log only). No network access, no other processes touched.

## Building

Requirements: `clang`, `lld` (`lld-link`) and `llvm-dlltool` (LLVM 15+). No Windows SDK or C runtime needed - the plugin is freestanding and imports only from `kernel32.dll`.

```sh
./build.sh
```

This produces `HitmanFOVFix.asi` (32-bit DLL). On Windows, the same commands work from a shell with LLVM installed.

## Install

1. Copy `HitmanFOVFix.asi` and `HitmanFOVFix.ini` into `<game folder>\scripts\`.
2. Load it with an ASI loader: dxWrapper (`LoadPlugins = 1` in dxwrapper.ini, as used by Mulder's Enhancement Pack) or Ultimate ASI Loader.
3. Check `scripts\HitmanFOVFix.log` after starting the game.

## Files

| File | Purpose |
|---|---|
| `HitmanFOVFix.c` | Plugin source |
| `kernel32.def` | Import definitions used to generate the kernel32 import library |
| `build.sh` | Build script |
| `HitmanFOVFix.ini` | Default settings |

## Credits

- **Mulder** - Hitman: Blood Money Enhancement Pack (mulderland.com)
- **nemesis2000** - Widescreen Fix, which this is designed to work alongside
- Made with the help of an AI assistant (Claude by Anthropic): the AI analysed the game code and wrote the plugin; testing, tuning and release decisions were done by the author.
