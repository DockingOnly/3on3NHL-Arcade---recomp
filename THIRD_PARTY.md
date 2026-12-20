# Third-party software

The release contains code from these projects. Their license texts are in
[`dist/licenses/`](dist/licenses) and ship in the release's `licenses` folder.

| Project | License | Where it is in the release |
|---|---|---|
| [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) v0.10.0, including code derived from [Xenia](https://xenia.jp) | BSD 3-Clause | `rexruntime.dll`, `rexgpu-xenos.dll`, `nhl3on3.exe` |
| [FFmpeg](https://ffmpeg.org) (libavcodec, libavutil), commit `0604b464c7` | LGPL 2.1 or later | `rexruntime.dll` |
| [libmspack](https://www.cabextract.org.uk/libmspack/), commit `3059077` | LGPL 2.1 | `rexruntime.dll` |
| [SDL 3](https://www.libsdl.org) | zlib | `rexruntime.dll` |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT | `rexruntime.dll`, `nhl3on3.exe` |
| [spdlog](https://github.com/gabime/spdlog) | MIT | all binaries |
| [fmt](https://github.com/fmtlib/fmt) | MIT | all binaries (through spdlog) |
| [o1heap](https://github.com/pavel-kirienko/o1heap) | MIT | `rexruntime.dll` |
| [xxHash](https://github.com/Cyan4973/xxHash) | BSD 2-Clause | `nhl3on3.exe` |
| [toml++](https://github.com/marzer/tomlplusplus) | MIT | `rexruntime.dll` (settings file loader) |
| [SIMDe](https://github.com/simd-everywhere/simde) | MIT | `nhl3on3.exe` |
| [UTF8-CPP](https://github.com/nemtrif/utfcpp) | Boost Software License 1.0 | header-only, used by the ReXGlue runtime |
| [3on3ArcadeRecomp](https://github.com/startupandhold/3on3ArcadeRecomp) by startupandhold (online play: Xbox LIVE/XNet emulation, tunnel client, lockstep relay, team lobby; roster loader; front-end mod and its patcher; saved in-game options; menu text overrides and intro skip) | MIT | `nhl3on3.exe` |
| [stb_image](https://github.com/nothings/stb) by Sean Barrett (`thirdparty/stb_image.h`, roster-pack art) | MIT or public domain (MIT chosen) | `nhl3on3.exe` |
| [Dock UI](https://github.com/DockingOnly/dock-ui) by DockingOnly, commit `3656da0` (the game's toasts and cards, and the launcher's look; a git submodule) | MIT | `nhl3on3.exe` (source in `buildkit/source/thirdparty/dock-ui`); `NHL 3on3 Launcher.exe` (its WPF library, Dock.Wpf: the launcher's look, achievements page and toasts) |
| [Inter](https://github.com/rsms/inter) 4.1, through Dock UI | SIL Open Font License 1.1 | the build kit only (`buildkit/source/thirdparty/dock-ui/fonts`, with `OFL.txt`); Windows builds use Segoe UI |

## Art

KC's hockey mask (`roster/secrets/kc_mask_model.bin`, and the mask baked into
`roster/secrets/kc_face.png`) is adapted from
["Casey Jones mask (TMNT)"](https://sketchfab.com/3d-models/casey-jones-mask-tmnt-65a664a1f6804809824da99bf81f2911)
by [jcwiki](https://sketchfab.com/jcwiki), licensed under
[CC BY 4.0](http://creativecommons.org/licenses/by/4.0/). Changes: scaled, tilted and bent to
fit the game's head model, its texture baked into the face map, the mesh made two-sided
(`tools/fit_secret_mask.py`).

The dedicated server in [`server/`](server/README.md) (not part of the release) is taken from
[3on3ArcadeRecomp](https://github.com/startupandhold/3on3ArcadeRecomp) by startupandhold
(MIT), commit `fa2120f`. The Oracle Cloud setup in `server/deploy/oracle/` is this port's own.

Patch `0004` in [`patches/rexglue`](patches/rexglue/README.md) ports the `resolve_downscale`
shader from [Xenia Canary](https://github.com/xenia-canary/xenia-canary) (BSD 3-Clause, the
same license as the Xenia-derived code in ReXGlue, whose notice is in `ReXGlue.txt`).

Releases built with the launcher also contain a build kit (`buildkit/`) that the launcher
compiles the game from on the player's PC. `buildkit/sdk` is the ReXGlue SDK install: the DLLs
above, their import and static libraries (built from the projects above), and headers of
ReXGlue, SDL 3, Dear ImGui, spdlog, fmt, SIMDe, toml++, UTF8-CPP and xxHash. It also contains
`TracyClient.dll` from [Tracy](https://github.com/wolfpld/tracy) (BSD 3-Clause, `Tracy.txt`),
which the SDK's CMake package expects but the game does not load. `buildkit/source` is this
repository's source, including `thirdparty/stb_image.h`. The game itself is compiled on the
player's PC with Microsoft's C++ Build Tools, which the launcher installs from Microsoft, under
Microsoft's license terms, if they are missing.

The launcher is a .NET 8 application. The self-contained build includes Microsoft's .NET runtime,
redistributed under the Microsoft .NET Library License (`dotnet-LICENSE.txt`), with its
third-party notices in `dotnet-ThirdPartyNotices.txt`.

## LGPL components

FFmpeg is built without GPL, version-3 or non-free components (`CONFIG_GPL 0`,
`CONFIG_VERSION3 0`, `CONFIG_NONFREE 0`). FFmpeg and libmspack are linked statically into
`rexruntime.dll`. To use a modified version of either, rebuild `rexruntime.dll` from the
ReXGlue source (FFmpeg and libmspack are its `thirdparty/FFmpeg` and `thirdparty/libmspack`
submodules at the commits above) following [BUILDING.md](BUILDING.md), and replace the DLL in
the release folder. The complete source for this port and its build instructions are in this
repository.
