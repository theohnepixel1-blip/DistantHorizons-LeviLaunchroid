// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/LodConfig.hpp"
#include "core/Math.hpp"

#include <cstdint>
#include <vector>

namespace dh {

struct LodTile {
    int level = 0;
    int tileX = 0; // Chunk coordinate of the minimum corner.
    int tileZ = 0;
    int sizeChunks = 8;
    int resolution = 16;
    float distance = 0.0f; // Nearest distance to the camera, in chunks.
    Aabb bounds;
    std::uint64_t key = 0;
};

struct TileSelection {
    std::vector<LodTile> tiles; // Sorted near to far.
    int culled = 0;
    int startLevel = 0;
    bool budgetLimited = false;
};

[[nodiscard]] std::uint64_t lodTileKey(int level, int tileX, int tileZ);
[[nodiscard]] int floorDiv(int value, int divisor);

// A quadtree cover of the ring around the camera. Each deeper level is twice as
// coarse and starts twice as far away, so triangle count stays flat while the
// visible distance grows. If the result is larger than maxLodChunks, the ring is
// coarsened until it fits.
[[nodiscard]] TileSelection selectLodTiles(LodConfig const& config, Vec3 cameraWorld,
                                           Frustum const* frustum);

} // namespace dh
