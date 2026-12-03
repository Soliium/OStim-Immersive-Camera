# OImmersive Camera — source

An SKSE plugin that makes the camera follow a chosen body node during OStim Standalone scenes the player is in. Orbit, zoom and free-camera flight work as normal, and the camera eases in and out. It's the OStim version of SexLab Immersive Camera.

This repository holds only the source code. **To use the mod, download the release from [LoversLab](https://www.loverslab.com/files/file/53329-oimmersive-camera/)**, not from here. The release has the DLL and the INI with all settings and their defaults.

## Source layout

| Path | What it does |
|---|---|
| `main.cpp` | Plugin entry point and startup |
| `Config.*` | INI settings: definitions, loading and saving |
| `Core.h` | Game-independent logic (smoothing, parsing and so on) |
| `Camera.*` | Moves the third-person pivot and the free camera toward the target |
| `Hooks.*` | Camera update hook |
| `Targets.*` | Picks the actor and the body node to follow |
| `Input.*` | Toggle and cycle keys |
| `Menu.*` | Settings page for SKSE Menu Framework |
| `PPA/` | Optional Accurate Penetration integration (thrust effect) |
| `OStim/` | Reads the player's OStim Standalone scene, through OStim's native thread interface or, on versions it doesn't know, OStim's mod events |

## Building

This repo doesn't include build files. Set up your own SKSE plugin project (for example from a CommonLibSSE-NG template), add the files in `src`, and use `PCH.h` as the precompiled header.

Dependencies:

- [CommonLibSSE-NG](https://github.com/CharmedBaryon/CommonLibSSE-NG)
- [SimpleIni](https://github.com/brofield/simpleini)
- [spdlog](https://github.com/gabime/spdlog)
- `SKSEMenuFramework.h` from [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352)

All except the menu framework and OStim headers are available through vcpkg. Build for x64 with MSVC and C++23. The result is a single DLL that works on SE 1.5.97 and every AE runtime through the Address Library.

## Credits

- CommonLibSSE-NG, by the CommonLib contributors
- SKSE Menu Framework, by Thiago099
- SmoothCam, by mwilsnd, for the camera position write this mod reuses
- OStim Standalone, by VersuchDrei and contributors, for its thread interface and events

## License

Public domain under [the Unlicense](LICENSE). Do whatever you want with the code; no credit needed.
