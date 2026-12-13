// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>

namespace dh {

// Quality presets choose how many samples each LOD tile keeps.
enum class Quality : std::uint8_t { Low = 0, Medium = 1, High = 2, Ultra = 3 };

struct LodConfig {
    // LOD render distance, in chunks, measured from the player.
    int renderDistanceChunks = 512;
    // Hard cap on the number of LOD tiles. The engine coarsens the near ring
    // until the selection fits this number.
    int maxLodChunks = 4096;
    // Vanilla chunks inside this radius are skipped: the game already draws them.
    int nearClipChunks = 16;
    // Distance, in chunks, at which level 0 (the finest LOD) starts.
    int detailStartChunks = 24;
    // Each level starts this many times farther away than the level before.
    float detailDropOff = 2.0f;
    // Highest quadtree level. Level L tiles cover baseTileChunks << L chunks.
    int maxDetailLevel = 7;
    // Size of a level 0 tile, in chunks.
    int baseTileChunks = 8;
    // Samples per tile edge at level 0. Coarser levels keep fewer samples.
    Quality quality = Quality::Medium;
    // Skip tiles outside the camera frustum.
    bool frustumCulling = true;
    // Fade the far edge of the LODs into the fog colour in the renderer.
    bool fogBlend = true;
    // Worker threads for mesh building. 0 = auto.
    int buildThreads = 0;
    // Built meshes accepted per engine update. Keeps frame time flat.
    int maxUploadsPerUpdate = 2;
    // Do not start a build when this many meshes already wait for upload.
    int maxPendingUploads = 24;
    // Extra Y offset of the LOD surface, in blocks. Small values hide z-fighting
    // where LODs meet vanilla chunks.
    float surfaceOffset = 0.02f;

    void sanitize() {
        renderDistanceChunks = std::clamp(renderDistanceChunks, 32, 8192);
        maxLodChunks = std::clamp(maxLodChunks, 64, 262144);
        nearClipChunks = std::clamp(nearClipChunks, 2, 64);
        detailStartChunks = std::clamp(detailStartChunks, nearClipChunks, 256);
        detailDropOff = std::clamp(detailDropOff, 1.15f, 4.0f);
        maxDetailLevel = std::clamp(maxDetailLevel, 0, 10);
        baseTileChunks = std::clamp(baseTileChunks, 2, 32);
        buildThreads = std::clamp(buildThreads, 0, 8);
        maxUploadsPerUpdate = std::clamp(maxUploadsPerUpdate, 1, 64);
        maxPendingUploads = std::clamp(maxPendingUploads, 1, 512);
        surfaceOffset = std::clamp(surfaceOffset, 0.0f, 1.0f);
    }

    [[nodiscard]] int samplesPerTile(int level) const {
        const int base = quality == Quality::Low      ? 8
                         : quality == Quality::Medium ? 16
                         : quality == Quality::High   ? 32
                                                      : 64;
        int samples = base >> std::min(level, 4);
        return std::max(samples, 2);
    }

    [[nodiscard]] int tileSizeChunks(int level) const {
        return baseTileChunks << std::max(level, 0);
    }
};

} // namespace dh
