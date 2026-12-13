// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/BlockTable.hpp"
#include "core/LodConfig.hpp"
#include "core/LodTiles.hpp"
#include "core/TextureAtlas.hpp"
#include "core/WorldSource.hpp"

#include <cstdint>
#include <vector>

namespace dh {

struct LodVertex {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float u = 0.0f; // Texture repeats: the shader takes fract(u).
    float v = 0.0f;
    std::uint32_t color = 0xffffffffu;
    std::uint16_t tile = 0;
    std::uint8_t shade = 255;
    std::uint8_t ao = 255;
};

struct LodMesh {
    std::uint64_t key = 0;
    int level = 0;
    int tileX = 0;
    int tileZ = 0;
    Aabb bounds;
    std::vector<LodVertex> vertices;
    std::vector<std::uint32_t> indices;

    [[nodiscard]] std::size_t triangleCount() const { return indices.size() / 3; }
    [[nodiscard]] std::size_t byteSize() const {
        return vertices.size() * sizeof(LodVertex) + indices.size() * sizeof(std::uint32_t);
    }
};

// The surface is a smooth corner heightfield: two triangles per cell follow the
// sampled slope, steep cells use the side texture, and short skirts hide the
// seam where tiles of different levels meet. Texture repeats are world-locked.
[[nodiscard]] LodMesh buildLodMesh(LodTile const& tile, IWorldSource const& world, BlockTable const& blocks,
                                   TextureAtlas const& atlas, LodConfig const& config);

} // namespace dh
