# Porting plan

This file lists the work that is still missing between this repository and a
mod that draws Distant Horizons style terrain in Minecraft Bedrock on Android.

The portable LOD core is done. The missing parts are the two edges: world input
and the renderer backend.

```
level chunks ──► IWorldSource ──► LodEngine ──► LodMesh list ──► GLES/Vulkan
   (missing)        (interface)      (done)        (done)          (missing)
```

## 1. World data source

`dh::IWorldSource` has one method:

```cpp
bool sample(int blockX, int blockZ, Column& out) const;
```

A `Column` holds the surface height, the top and side block ids and a biome id.
The synthetic implementation is for tests and the preview. The Android
implementation must read the real level.

Needed engine access:

- The client `Level` or `BlockSource` for the current dimension.
- A way to list loaded chunks and their sub-chunks.
- `LevelChunk::getHeightmap()` or the block at `(x, y, z)`.
- Biome data for tinting.

Find the functions with the scanner in `tools/scan_signatures.py`. BedrockTools
already publishes candidates for `BlockSourceGetBlock`, `BlockSourceGetBiome`
and `LevelInit`. Verify each one against the target build first.

Do not call the game from worker threads. Snapshot the columns the builder needs
into a small, immutable structure on the game thread, then hand that snapshot to
`LodBuilder`. The current mesher copies heights and block ids, so a snapshot per
build job is enough.

A first version can cache only the chunks the game already loaded. Distant
terrain outside the vanilla render distance needs either a chunk cache on disk
or generated data, which is a larger project.

## 2. Renderer backend

`RenderLevel` is `void(LevelRenderer*, ScreenContext*, View*)`. The detour must
keep the original call and draw the LOD pass at the right point:

- `before`: draw opaque LODs before the vanilla chunks if you want them behind
  the near world.
- `after`: draw after the level. This is the safer first test.

The draw path used by other Android mods is the game's own tessellator:

1. Resolve `TessellatorBegin`, `TessellatorColor`, `TessellatorVertex` and
   `MeshHelpersRenderMeshImmediately2`.
2. Create a tessellator for the LOD material.
3. For each mesh, upload or stream the vertices and call the render helper with
   the `ScreenContext` from the hook.
4. Draw opaque first, then water with blending.

This avoids writing a full GL program, but it still needs a correct material and
the game's vertex format. The Windows port uses a custom `DH_Terrain` material;
the Android equivalent must be built with the game's render material group, or
the mesh must be drawn with a custom GLES program while the engine's state is
known.

Open questions that need a device:

- The exact material handle and its lifetime.
- The projection and view matrices. They are reachable from the level renderer,
  but the offsets differ per version.
- The depth buffer format and the far plane. Distant terrain needs a far plane
  of tens of thousands of blocks. The Windows port pushes the local projection;
  the Android backend can do the same with `glClipControl` or a second pass.
- Fog colour and sky colour, so the LOD edge matches the vanilla horizon.

Until those are solved, keep the detour disabled. A wrong inline hook crashes
the game before it can log anything.

## 3. Vanilla stitching

The engine skips `nearClipChunks` because the game already draws that area. The
first LOD ring must overlap the vanilla edge slightly and fade out. The current
config has `fogBlend` but the renderer does not use it yet.

Two things are needed:

- Clip LODs inside the vanilla distance in the vertex shader (or on the CPU).
- Blend the LOD edge to the fog colour over the last 10-15% of the radius.

## 4. Textures and biome tint

The bundled atlas is a placeholder that makes the preview readable. For the
game, read the block textures from the active resource pack, average them per
face and build the atlas at startup. `TextureAtlas::loadDirectory` can load PNG
files, so a small resource-pack reader is enough for a first version.

Biome tint is applied per column in `buildLodMesh`. Use the game's biome colour
instead of the four hard-coded test biomes.

## 5. Safety checklist

- Verify every signature against the exact game build.
- Run the mod in an isolated LeviLaunchroid version.
- Keep `config.json` backups; a bad value is clamped, but a bad build can crash.
- Test with a flat world first, then a normal world, then a server world.
- Check `adb logcat` for the `Distant Horizons` tag.
- Do not ship a hook that is not tested on the target version.

## What was reused

The engine design (quadtree, detail levels, near clip, async building) follows
the GPL-3.0 Distant-Horizons-Bedrock port. No Windows, D3D or LeviLamina code is
compiled here. The signature patterns are MIT-licensed BedrockTools data.
