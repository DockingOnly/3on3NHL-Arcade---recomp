# ReXGlue patches

Fixes to [ReXGlue](https://github.com/rexglue/rexglue-sdk) v0.10.0 (`c94f5eb`) that this port
needs. Apply them to the SDK source before building it (see [BUILDING.md](../../BUILDING.md)):

```
cd rexglue-sdk
git apply <path-to-this-repo>/patches/rexglue/0001-input-system-lock.patch
git apply <path-to-this-repo>/patches/rexglue/0002-codegen-vpk-unsigned-alias.patch
git apply <path-to-this-repo>/patches/rexglue/0004-scaled-resolve-downscale-layout.patch
git apply <path-to-this-repo>/patches/rexglue/0005-wait-reg-mem-spin-before-sleep.patch
git apply <path-to-this-repo>/patches/rexglue/0006-texture-watch-race.patch
git apply <path-to-this-repo>/patches/rexglue/0007-present-queue.patch
git apply <path-to-this-repo>/patches/rexglue/0008-deferred-resolve-readbacks.patch
git apply <path-to-this-repo>/patches/rexglue/0009-stencil-zero-tiles.patch
git apply <path-to-this-repo>/patches/rexglue/0010-wait-reg-mem-precise-sleep.patch
git apply <path-to-this-repo>/patches/rexglue/0011-resolve-readbacks-on-demand.patch
git apply <path-to-this-repo>/patches/rexglue/0012-overlay-scale.patch
git apply <path-to-this-repo>/patches/rexglue/0013-perf-log.patch
git apply <path-to-this-repo>/patches/rexglue/0014-resolve-results-in-flight.patch
git apply <path-to-this-repo>/patches/rexglue/0015-msaa-max-samples.patch
```

There is no `0003`: it added Android support, which this port no longer has.

| Patch | Symptom without it | Cause |
|---|---|---|
| `0001-input-system-lock.patch` | Game hangs on the loading screen after pressing Start (Debug builds show "vector iterators incompatible" in `rexruntimed.dll`). | `InputSystem` has no locking; the game polls input from two threads while `RefreshDevices()` rebuilds the device list. Adds a mutex. |
| `0002-codegen-vpk-unsigned-alias.patch` | Intro movies show green/orange striped corruption. | Codegen for `vpkuwus`/`vpkuhus` writes the destination element by element, corrupting the result when it is also a source register (as in the VP6 decoder). Builds into a temporary instead. Rerun codegen after applying. |
| `0004-scaled-resolve-downscale-layout.patch` | With `resolution_scale` above 1, text the game builds at runtime (menu labels, "ADVANCE", the faceoff countdown, the scoreboard) loses letters or goes blank. | The text is drawn on the GPU and read back to the CPU. With resolution scaling, the readback shrinks the scaled resolve back to 1x, but the shader treated the scaled data as a flat `scale_x * scale_y` copy of each pixel, while scaled resolves are stored in Xenia's group-packed layout, so it read the wrong pixels. Ports the corrected `resolve_downscale` shader from Xenia Canary (HLSL and GLSL) and regenerates the D3D12 and SPIR-V bytecode. The Vulkan build is compiled and validated but not yet tested in game. |
| `0005-wait-reg-mem-spin-before-sleep.patch` | Matches at `resolution_scale=3` run a few fps slower than they need to. | The game makes the GPU command stream wait (`WAIT_REG_MEM`) for the CPU to finish with data it just read back. Each time the value wasn't there yet, the command processor slept at least ~1 ms, usually far longer than the CPU needed. Adds `wait_reg_mem_spin_us` (default 2000): poll with yields for that long before sleeping. |
| `0006-texture-watch-race.patch` | In about two of three matches the scoreboard clock and score are blank for the whole match, and other text loses letters ("ADVANCE" shows as "A&nbsp;&nbsp;&nbsp;ANCE"), at any resolution. | The game writes glyphs into a font texture with the CPU as text first needs them. A CPU write landing between a texture's upload and the start of its write watch invalidated and unprotected the pages without telling the texture, which then kept the old data. Leaves such a texture outdated so it reloads on its next use. |
| `0007-present-queue.patch` | The frame rate drops to 12-30 fps at any resolution when the NVIDIA driver limits the frame rate (Max Frame Rate, or G-SYNC with V-Sync and Low Latency Mode Ultra / Reflex) or forces V-Sync. | Presenting shared the GPU queue with emulation, and the driver holds that queue's lock while it waits out its frame limit inside `Present`, so every emulated GPU submission waited behind it. Paints and presents on a queue of its own (`d3d12_present_queue`), handing frames over with GPU-side waits. |
| `0008-deferred-resolve-readbacks.patch` | Higher resolution scales drop below 60 fps: with `readback_resolve = full` the GPU emulation waited for the GPU after every resolve (10 to 17 times a frame), so the CPU and GPU took turns instead of working together. | Writes resolve results to guest memory, and the fences and interrupts after them, when the GPU has completed them, like the console GPU, and only waits where the command stream itself needs a value (`readback_resolve_deferred`). |
| `0009-stencil-zero-tiles.patch` | About 1 ms of GPU time per frame at 3x resolution goes to copying stencil that is always zero: the game flips a shadow depth buffer between 1x and 4x MSAA 14 times a frame, and on NVIDIA each stencil copy takes 8 extra draws. | Tracks per EDRAM tile whether the stencil may be nonzero and skips copying it when it is all zero. |
| `0010-wait-reg-mem-precise-sleep.patch` | At 3x resolution a frame is missed every few seconds even though the GPU has time to spare. | The command processor slept at least a millisecond while waiting for the game's per-frame handshakes, waking late; it now sleeps in 250 microsecond steps with a high-resolution timer (`wait_reg_mem_sleep_us`). |
| `0011-resolve-readbacks-on-demand.patch` | About 15 MB of resolve results a frame (900 MB/s) are copied to guest memory, CPU time that lighter hardware can't spare. | Nearly all of it is overwritten by the next resolve before the game reads it. Implements physical memory data providers: a completed readback leaves its guest pages inaccessible, and the first access copies it in (`readback_resolve_on_demand`). |
| `0012-overlay-scale.patch` | At 4K with 100% Windows display scaling the overlays (achievements list and pop-ups, console, debug) are tiny: a 640-pixel window with a 10-pixel font. | They were sized by display scaling alone. ImGui now works in units of the display scaling or, if larger, whole multiples of 1080 lines of window height (2x at 4K), with fonts rasterized at that size so text stays sharp. `ui_scale` overrides it (0 = automatic). |
| `0013-perf-log.patch` | A log from a slow machine doesn't say what limits the frame rate there (on a tester's RTX 3070 at 2x it fell to 30 fps). | Every `gpu_perf_log_seconds` (default 5, 0 = off) logs a `[perf]` line: fps, worst frame, resolution scale, host GPU busy time and time per frame (timestamp queries around each submission), how the GPU emulation thread split its time between working, waiting for the GPU and waiting for the game, and a guess at the limit when below 57 fps. |
| `0014-resolve-results-in-flight.patch` | Slower PCs drop from 60 to 30 fps in matches (a tester's RTX 3070 and i9-10850K at 2x); at 3x even an RTX 4080 misses frames. | Three times a frame the game has the GPU interrupt the CPU to run a callback and waits for it. With 0008 that interrupt waited behind the resolve results before it, so the command processor stopped until the host GPU had finished everything submitted (6-8 ms a frame at 3x). A resolve result is now protected for on-demand access (0011) as soon as its copy is submitted, so fences and interrupts reach the game at once and a thread touching a result the GPU hasn't finished waits for just that one (`readback_resolve_on_demand_in_flight`). Also trims two per-register-write costs. |
| `0015-msaa-max-samples.patch` | No way to trade the game's 4x anti-aliasing for speed: at 2x and 3x resolution it is a large share of the GPU time on mid-range cards. | Adds `msaa_max_samples` (4, 2 or 1; restart to change), which lowers the MSAA mode where the game writes `RB_SURFACE_INFO`, so the render target cache, clears and resolves all see the same sample count and the EDRAM layout is the game's. 2 is clean and takes 3x from 53% to 44% GPU load on an RTX 4080; 1 breaks the ice reflections, so the game's menu offers 4X and 2X only. |

Upstream: the movie bug is [rexglue-sdk#364](https://github.com/rexglue/rexglue-sdk/issues/364);
[rexglue-sdk#426](https://github.com/rexglue/rexglue-sdk/pull/426) includes an equivalent fix.
Remove a patch once a ReXGlue release contains its fix.
