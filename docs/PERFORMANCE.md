# Performance notes

The goal is a flat frame time, not the highest possible triangle count.

## Why the current pipeline is cheap

- **Quadtree cover.** A 512-chunk ring needs about 90 tiles at medium quality,
  not thousands. Each level doubles the cell size and halves the sample count.
- **Near-first queue.** `LodBuilder` is a priority queue ordered by tile
  distance. What the player sees first is built first.
- **Cancellation by epoch.** Moving the camera starts a new epoch. Queued and
  finished work from the old epoch is dropped without touching a mutex per
  triangle.
- **Upload budget.** `maxUploadsPerUpdate` limits how many meshes the game thread
  accepts in one update. The frame does not stall on a burst of finished meshes.
- **Bounded queue.** The engine stops queueing when
  `maxPendingUploads` meshes wait for upload.
- **Frustum culling.** Tiles outside the camera frustum are skipped before
  meshing in the preview flow, and at selection time in the engine.
- **Near clip.** The vanilla world already draws the nearest chunks. The LOD
  ring starts outside them.
- **Corner heightfield.** Two triangles per LOD cell follow the sampled slope;
  there are no per-block walls. Short skirts hide level seams.
- **Mip chain.** The atlas is averaged down to 1x1 per tile. At distance the
  renderer samples the tile average, so there is no shimmer.
- **No allocations per frame.** The mesher allocates per tile on a worker
  thread; the game thread only moves finished meshes into a map.

## What still costs time

- A full ring rebuild after a long teleport. The queue spreads it over frames,
  but the near tiles arrive first.
- Ultra quality at a 512-chunk radius: the preview builds about 90 tiles and
  about 260k triangles in about 200 ms on a desktop CPU. A phone is slower.
  Medium quality is the default for a reason.
- Water is a separate transparent pass. Keep it off on low-end devices until the
  renderer is stable.

These are **desktop preview timings**, not phone measurements. Measure on the
target device with `adb shell dumpsys gfxinfo` or the game's own frame counter.

## Suggested settings

| Device | Distance | Max tiles | Quality | Threads |
| --- | --- | --- | --- | --- |
| Low-end phone | 256 | 1024 | Low | 1 |
| Normal phone | 512 | 4096 | Medium | 2 |
| High-end phone | 1024 | 8192 | High | 3 |

`maxLodChunks` is a hard cap. If the quadtree needs more leaves, the engine
coarsens the near ring until it fits, so the cap protects memory even if the
distance is set very high.

## Measuring the core on a phone

Turn on **Run CPU self test** in the Mod Menu. It builds a ring at the current
settings (capped to 384 chunks) and writes tiles, triangles and milliseconds to
the HUD and logcat. This measures the CPU side only; it does not touch the GPU.

## Known visual limits

- LOD tiles of different levels can leave a thin seam. The renderer must blend
  the edge into fog; `fogBlend` is stored but not used yet.
- The preview has no vanilla chunks, so it shows the unstitched LOD ring from
  the camera out.
- The bundled textures are placeholders for the preview. The game should use the
  active resource pack.
