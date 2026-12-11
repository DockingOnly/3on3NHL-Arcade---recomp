# Building

Windows 10/11 x64. The build needs your own copy of the game: the recompiler reads its
`default.xex`, which is why there is no CI.

## Requirements

- Visual Studio 2022 or newer with the **Desktop development with C++** workload and the
  individual components **C++ Clang Compiler for Windows** (Clang 20+) and
  **MSBuild support for LLVM (clang-cl) toolset**. CMake 3.25+ and Ninja come with Visual Studio.
- Git.
- .NET 8 SDK or newer (for the launcher only).
- Your 3 on 3 NHL Arcade XBLA package (title ID `58410975`).

Run all build commands from an **x64 Native Tools / Developer PowerShell** for Visual Studio,
with Visual Studio's Clang on `PATH`, e.g.
`$env:PATH = "$env:VCINSTALLDIR\Tools\Llvm\x64\bin;$env:PATH"`.

## 1. Build the ReXGlue SDK

```
git clone --recursive --branch v0.10.0 https://github.com/rexglue/rexglue-sdk.git
cd rexglue-sdk
git apply <this-repo>/patches/rexglue/0001-input-system-lock.patch
git apply <this-repo>/patches/rexglue/0002-codegen-vpk-unsigned-alias.patch
git apply <this-repo>/patches/rexglue/0004-scaled-resolve-downscale-layout.patch
git apply <this-repo>/patches/rexglue/0005-wait-reg-mem-spin-before-sleep.patch
git apply <this-repo>/patches/rexglue/0006-texture-watch-race.patch
git apply <this-repo>/patches/rexglue/0007-present-queue.patch
git apply <this-repo>/patches/rexglue/0008-deferred-resolve-readbacks.patch
git apply <this-repo>/patches/rexglue/0009-stencil-zero-tiles.patch
git apply <this-repo>/patches/rexglue/0010-wait-reg-mem-precise-sleep.patch
git apply <this-repo>/patches/rexglue/0011-resolve-readbacks-on-demand.patch
git apply <this-repo>/patches/rexglue/0012-overlay-scale.patch
git apply <this-repo>/patches/rexglue/0013-perf-log.patch
git apply <this-repo>/patches/rexglue/0014-resolve-results-in-flight.patch
git apply <this-repo>/patches/rexglue/0015-msaa-max-samples.patch
cmake --preset win-amd64
cmake --build out/build/win-amd64 --target install
```

The install step registers the SDK with CMake, so this project finds it automatically.
See [patches/rexglue](patches/rexglue/README.md) for what the patches fix.

**Symlinks:** some SDK submodules contain symlinks (e.g. `thirdparty/libmspack`). If Git has
`core.symlinks=false` (the Windows default without Developer Mode), they check out as one-line
text files and the build fails with errors on line 1 of files such as `lzxd.c`. Enable Developer
Mode and clone with `git -c core.symlinks=true clone ...`, or replace each such file with a copy
of the file it points to.

## 2. Add the game files

Unpack the XBLA package so that `default.xex` ends up at `game/extracted/default.xex` in this
repository (for example with Velocity or Horizon). The `game/` folder is ignored by Git.

## 3. Build the game

```
cmake --preset win-amd64-release
cmake --build --preset win-amd64-release
```

The first build runs the recompiler (about a minute), which writes roughly 230 MB of C++ to
`generated/default/`, then compiles it, which takes a while. The result is
`out/build/win-amd64-release/nhl3on3.exe` with its DLLs and `nhl3on3.toml`. It finds
`game/extracted` on its own; pass `--game_data_root=<folder>` to use another copy.

Other presets: `win-amd64-debug` (slow, for tracking down crashes) and
`win-amd64-relwithdebinfo` (optimized, with debug info). Release is built at `-O2` on purpose:
at `-O3` the in-game scoreboard does not render.

What's in this repository:

| Path | Purpose |
|---|---|
| `nhl3on3_manifest.toml` | ReXGlue project manifest: which XEX to recompile |
| `nhl3on3_functions.toml` | Functions the recompiler's analysis misses (C++ thunks, leaf getters reached only through vtables or callbacks), and mid-function hooks (`[[midasm_hook]]`) into the front end |
| `nhl3on3.toml` | Runtime settings, copied next to the executable |
| `src/` | The app class and kernel exports the runtime lacks or only stubs |
| `launcher/` | The launcher (C#, WPF, .NET 8): builds the game from the player's copy |
| `tools/` | `make_release.ps1` (assembles a release with the build kit), `make_icon.ps1`, and the Python tools for the game's files (see below) |
| `patches/rexglue/` | Fixes the port needs in ReXGlue |
| `dist/` | Player README and license texts shipped with releases |
| `docs/images/` | Screenshots for the README |

The recompiler's generated C++ (`generated/default/`) is built locally and never committed.

### Python tools

Python 3, standard library only unless noted. Ported from
[3on3ArcadeRecomp](https://github.com/startupandhold/3on3ArcadeRecomp) (MIT) except where noted.

| Tool | What it does |
|---|---|
| `ui_mod.py GAME_DIR --emit-cpp` | Builds the front-end mod (ActionScript patches to the menu screens in `data0.big`) and writes it to `src/nhl3on3_ui_patches.inc`, which the game applies to the player's copy at startup. Re-run it after changing a patch. `--check` prints the disassembly of every patched function; without a flag it patches `GAME_DIR` directly. |
| `apt_dis.py` | Disassembles the ActionScript in an EA Apt screen (`.apt` plus its `.const`) |
| `ea_big.py` | Lists or extracts EA BIG archives, including the RefPack-compressed ones nested in `data0.big` |
| `ea_tdb.py` | Reads and edits the game database (`db/nhlng.db`) |
| `xenos_texture.py` | Decodes and encodes the Xbox 360 tiled DXT5 textures the portraits use |
| `roster_mod.py` | Roster packs: `init`, `slots`, `check`, `headshot` (needs Pillow), `pack` (this repository's), plus `apply` / `restore`, which write a roster into an extracted game without starting it (`roster_apply.py`, from 3on3ArcadeRecomp) |
| `portrait_style.py` | Shared portrait styles (ink, duotone, poster) for `roster_mod.py headshot --style`. Needs Pillow. This repository's. |
| `rw4_texture.py` | Reads and writes the game's RW4 player textures (faces DXT1, hair DXT3) with all their mips; `get` / `put` entries in `data0.big`. Needs numpy and Pillow. This repository's. |
| `paint_secret_faces.py` | Paints the secret players' faces from scratch into `roster/secrets/` (reads no game files). Needs numpy and OpenCV. This repository's. |
| `paint_secret_portraits.py` | Paints stand-in lineup portraits for the secret players from scratch (the shipped ones in `roster/secrets/` are cut out from supplied images with `roster_mod.py headshot`; this writes over them). Needs numpy and OpenCV. This repository's. |
| `paint_secret_jersey.py` | Paints Happy's Bruins jersey (`roster/secrets/happy_jersey*.png`: colour, shine and relief) on the game's jersey layout, read from the jersey model in your own `data0.big`. The game builds his jersey library from these at startup. Needs numpy and OpenCV. This repository's. |
| `paint_secret_clothes.py` | Paints Toxie's clothes (`roster/secrets/toxie_jersey*.png`, `toxie_pants.png`, `toxie_socks.png`): a dirty ripped shirt and torn dirty jeans on the game's jersey, pant and sock layouts, read from the models in your own `data0.big`. The game builds his jersey, pants and socks from these at startup. Needs numpy and OpenCV. This repository's. |
| `head_preview.py` | Renders a player head from your `data0.big` with a face PNG (`head_preview.py kc`), so a face can be checked without the game. Needs numpy and Pillow. This repository's. |
| `fetch_roster_facts.py` | Fills numbers, handedness and birth details in a `roster.json` from the NHL's public API. This repository's. |
| `extract_portraits.py` | Dumps the game's own 43 portraits to PNG for reference; keep the output out of the repository. Needs Pillow. This repository's. |

## 4. Build the launcher

The launcher (`launcher/`, WPF on .NET 8) takes the player's copy of the game and does steps
2 and 3 on their PC: it verifies the package (title ID and `default.xex` hash), unpacks it,
finds or installs Microsoft's C++ Build Tools, runs the recompiler and compiles the game.

```
dotnet publish launcher -c Release -r win-x64 --self-contained -p:PublishSingleFile=true -p:EnableCompressionInSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -o out/launcher
```

## 5. Assemble a release

Releases ship no game code and no prebuilt game. They ship the launcher plus a **build kit**:
this repository's sources and the installed, patched ReXGlue SDK (Release files only). The
launcher compiles `nhl3on3.exe` from the player's own copy.

```
pwsh tools/make_release.ps1 -SdkDir <rexglue-sdk>/out/install/win-amd64 -Zip
```

This publishes the launcher and writes `out/release/`:

| Path | What |
|---|---|
| `NHL 3on3 Launcher.exe` | The launcher |
| `buildkit/kit.json` | Kit version (the launcher's `<Version>`); when it changes, the launcher offers players a rebuild |
| `buildkit/source/` | `CMakeLists.txt`, `src/`, `thirdparty/`, the `.toml` files, `generated/rexglue.cmake` |
| `buildkit/sdk/` | The ReXGlue SDK install from step 1, without Debug/RelWithDebInfo files or unused headers |
| `README.txt`, `licenses/` | From `dist/`, plus this repository's `LICENSE` as `licenses/nhl3on3.txt` |

The script stops if anything from the game (`.xex`, `.big`, ...), `generated/default/` or an
`nhl3on3.exe` ends up in the folder. Build the SDK with every patch in `patches/rexglue`
applied: the kit ships it as is.

Bump `<Version>` in `launcher/Nhl3on3Launcher.csproj` for each release so existing players get
the rebuild prompt.

**Updates** (`launcher/Updater.cs`): the launcher installs the newest full GitHub release (not a
pre-release) from its `*-win-x64.zip` asset, so publish each release with `make_release.ps1 -Zip`'s
zip attached under that name and tag it `v<version>` matching `buildkit/kit.json`, or the
launcher refuses it. The download is checked against the SHA-256 GitHub lists for the asset,
unpacked into `.update\` next to the launcher, and each top-level item the zip holds is swapped in
by renaming (the old ones go to `.update\old`, put back if a move fails). The player's
`roster\headshots-user\` moves into the new `roster\`; `game\`, `nhl3on3.exe`, `nhl3on3.toml`,
`nhl3on3.build.json`, `launcher.json`, `video.pending`, `logs\` and `reports\` are never touched.
The new launcher deletes `.update\` and offers the rebuild. Under RecompLauncher the launcher
neither checks nor updates. `tools/make_icon.ps1` regenerates `launcher/launcher.ico`.

**How the launcher builds.** It finds Visual Studio 2026 or its Build Tools with `vswhere`, and
needs the MSVC x64 tools, Clang 20+, the CMake tools and a Windows SDK. If they're missing it
downloads `vs_buildtools.exe` from Microsoft, checks its Authenticode signature, and runs it
elevated with `--passive`. Then, in `%LOCALAPPDATA%\nhl3on3\build`, it copies
`buildkit/source`, points `nhl3on3_manifest.toml` at the unpacked game, and runs `cmake`
(Ninja, Clang, `CMAKE_PREFIX_PATH=buildkit/sdk`), the `nhl3on3_codegen` target, a second
configure to pick up the generated sources, and the build, at below-normal priority with one
job per GB of RAM beyond the first 2 GB (halved after an out-of-memory failure). It copies `nhl3on3.exe` and its DLLs next to itself, writes
`nhl3on3.build.json`, and deletes the build folder. A cancelled or failed build keeps the
folder and resumes on the next try. Everything is logged to `logs/build.log`.

To try the launcher against a kit somewhere else, set `NHL3ON3_BUILDKIT` to that `buildkit`
folder. A path given on the command line (or dropped on the launcher's icon) is picked as the
game copy.

`rexruntime.dll` contains FFmpeg and libmspack under the LGPL 2.1; see
[THIRD_PARTY.md](THIRD_PARTY.md) for how to rebuild it with modified versions.
