# Distant Horizons for LeviLaunchroid

A Distant Horizons style level-of-detail (LOD) engine for Minecraft Bedrock on
Android, built as a [LeviLaunchroid](https://github.com/LiteLDev/LeviLaunchroid)
native mod (`.so` + `.mcmod`).

The `core` CI job builds the LOD ring and renders an offline preview with the
bundled textures. Download the `preview` artifact from the latest passing build.
It is not an in-game screenshot.

## Status

**The LOD engine works. The in-game renderer is not attached yet.** Read this
before you install it.

Working now:

- The native mod loads in LeviLaunchroid, registers its Mod Menu page and shows
  a status panel on the HUD.
- Settings are saved to `config/config.json`:
  LOD distance, maximum LOD tiles, quality, threads, fog and culling.
- A quadtree selects LOD tiles. Tiles get bigger and keep fewer samples with
  distance, so the triangle count stays flat while the view reaches far away.
- The mesher builds a smooth corner heightfield, uses side textures on steep
  slopes, hides level seams with short skirts and uses world-locked texture
  coordinates.
- A 16x16 texture atlas with mipmaps ships with the mod, plus the option to
  override it from `resources/textures/blocks/*.png`.
- Mesh building runs on worker threads with a near-first queue, cancellation and
  a per-update upload cap.
- The CPU self-test builds a complete LOD ring and reports tiles, triangles and
  time on the HUD.
- The mod can resolve the game's `RenderLevel` function at runtime (read-only).

Not done yet:

- **No LOD terrain is drawn in Minecraft.** The game's chunk data source and the
  OpenGL ES draw pass are still missing. The next steps are listed in
  [docs/PORTING.md](docs/PORTING.md).
- No far-plane extension, no LOD fog hand-over, no vanilla chunk stitching.
- The bundled textures replace the game's block look only in the offline
  preview; the in-game path will need the resource pack.

A port of the Windows LeviLamina client mod is not a copy-and-compile job:
Minecraft Bedrock on Android uses a different loader (Preloader), a different
renderer (GLES/Vulkan) and different engine layouts. This repository contains
the portable core and the Android shell; the renderer backend is the remaining
work.

## Preview the core on a PC

The preview tool uses the same selection, mesher and atlas as the mod. It draws
with a small software rasterizer and writes a PNG.

```bash
python3 -m pip install pillow   # only for the textures and the icon
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

./build/dh_preview --width 1280 --height 720 --out preview.png \
  --distance 512 --chunks 4096 --quality ultra \
  --yaw 35 --pitch -10 --height-pos 120 \
  --textures resources/textures/blocks
```

Useful options: `--distance` (chunks), `--chunks` (tile cap), `--quality`
`low|medium|high|ultra`, `--near-clip`, `--detail-start`, `--fov`, `--no-fog`.

## Settings

| Option | Default | Meaning |
| --- | --- | --- |
| `renderDistanceChunks` | 512 | LOD distance from the player, in chunks. |
| `maxLodChunks` | 4096 | Hard cap on LOD tiles. The near ring is coarsened until it fits. |
| `nearClipChunks` | 16 | Vanilla radius that the LODs skip. |
| `detailStartChunks` | 24 | Distance where the finest LOD level starts. |
| `detailDropOff` | 2.0 | Each LOD level starts this many times farther away. |
| `maxDetailLevel` | 7 | Quadtree depth. Level 7 covers `8 << 7` chunks. |
| `baseTileChunks` | 8 | Size of a level 0 tile. |
| `quality` | 1 | 0 low, 1 medium, 2 high, 3 ultra. Samples per tile. |
| `buildThreads` | 3 | Worker threads. 0 picks a safe value. |
| `maxUploadsPerUpdate` | 2 | New meshes accepted per update. Keeps frame time flat. |
| `fogBlend` | true | Fade the LOD edge into fog in the renderer. |
| `frustumCulling` | true | Skip tiles outside the camera frustum. |

The two action toggles run when turned on: **Run CPU self test** and
**Check render target**.

## Install

1. Open the **Actions** tab and download the `DistantHorizons-arm64` artifact
   from a passing build. It contains a `.mcmod` and the raw `.so`.
2. Import the `.mcmod` in LeviLaunchroid and enable it.
3. Start the world. Open the Mod Menu. The Distant Horizons page has the
   settings and toggles. The HUD panel shows the current state.

At this stage the mod does not add terrain. The HUD says `GPU: not attached`
until the renderer port is finished.

Do not load the raw `.so` by itself. The package supplies the config and the
textures. A raw `.so` loads with 0 textures and 0 threads.

## Build the Android mod

Requirements: Android NDK r28c, CMake 3.22+, Ninja, Python 3 (for assets).

```bash
export ANDROID_NDK_HOME=/path/to/android-ndk-r28c
cmake -S . -B build-android -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28
cmake --build build-android --target mcmod
```

Output: `build-android/distant_horizons-0.1.1-arm64-v8a.mcmod`.

The CI workflow does the same build on every push.

## Reverse engineering data

The supplied `libminecraftpe.so` is an AArch64 ELF64 file, 343,574,896 bytes,
with 93,530 defined dynamic symbols and version strings for Bedrock
`1.26.70.03_RC2`. Function names are stripped; RTTI and source-path strings
remain.

These signatures from the MIT-licensed BedrockTools table match **exactly once**
in that binary:

| Target | RVA |
| --- | --- |
| `RenderLevel` | `0xAD43EC4` |
| `TessellatorBegin` | `0xA1C7D40` |
| `TessellatorColor` | `0xA1C82F4` |
| `TessellatorVertex` | `0xA1C8590` |
| `MeshHelpersRenderMeshImmediately2` | `0xAD0BCA8` |

Verify them yourself:

```bash
python3 tools/scan_signatures.py /path/to/libminecraftpe.so
```

The mod does not install a detour. See [docs/HOOKS.md](docs/HOOKS.md).

## Repository layout

```
src/core/     portable LOD engine (no Android or game headers)
src/mod/      LeviLaunchroid native mod shell
tools/        offline preview renderer and signature scanner
tests/        host tests for selection, meshing, threading and config
resources/    textures, icon
config/       default settings and JSON schema
docs/         porting plan, hook notes, performance notes
```

## Credits

- [Distant-Horizons-Bedrock](https://github.com/theaddonn/Distant-Horizons-Bedrock)
  by theaddonn, GPL-3.0. The design goal and settings names follow that port.
- [Distant Horizons](https://gitlab.com/distant-horizons-team/distant-horizons)
  by the Distant Horizons team.
- [Preloader SDK](https://github.com/LiteLDev/preloader-android) and
  [LeviLaunchroid](https://github.com/LiteLDev/LeviLaunchroid).
- [BedrockTools](https://github.com/QYCottage/BedrockTools) by RadiantByte, MIT,
  for the verified signature patterns.
- [stb](https://github.com/nothings/stb) for PNG loading and writing.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).
