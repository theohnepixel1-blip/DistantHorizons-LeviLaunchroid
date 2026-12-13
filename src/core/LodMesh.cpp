// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LodMesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dh {
namespace {

Rgba biomeTint(std::uint8_t biome) {
    switch (biome) {
        case 1: return {232, 246, 226, 255}; // forest
        case 2: return {255, 246, 222, 255}; // desert
        case 3: return {244, 250, 255, 255}; // snow
        default: return {255, 255, 255, 255}; // plains
    }
}

Rgba modulate(Rgba a, Rgba b) {
    auto mul = [](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>((static_cast<int>(x) * static_cast<int>(y) + 127) / 255);
    };
    return {mul(a.r, b.r), mul(a.g, b.g), mul(a.b, b.b), mul(a.a, b.a)};
}

struct Cell {
    std::uint16_t topTile = 0;
    std::uint16_t sideTile = 0;
    std::uint32_t color = 0xffffffffu;
    std::uint32_t sideColor = 0xffffffffu;
    bool water = false;
};

} // namespace

LodMesh buildLodMesh(LodTile const& tile, IWorldSource const& world, BlockTable const& blocks,
                     TextureAtlas const& atlas, LodConfig const& config) {
    LodMesh mesh;
    mesh.key = tile.key;
    mesh.level = tile.level;
    mesh.tileX = tile.tileX;
    mesh.tileZ = tile.tileZ;

    const int res = std::clamp(tile.resolution, 2, 64);
    const int grid = res + 1;
    const float tileBlocks = static_cast<float>(tile.sizeChunks) * 16.0f;
    const float step = tileBlocks / static_cast<float>(res);
    const float originX = static_cast<float>(tile.tileX) * 16.0f;
    const float originZ = static_cast<float>(tile.tileZ) * 16.0f;
    const int sea = world.seaLevel();
    const float waterY = static_cast<float>(sea) + 0.12f + config.surfaceOffset;

    // Heights live on cell corners, not cell centers. Two triangles per cell
    // then form a continuous slope instead of a stack of flat terraces. Four
    // samples per corner remove single-block spikes at coarse LOD levels.
    std::vector<float> cornerY(static_cast<std::size_t>(grid) * grid);
    for (int z = 0; z < grid; ++z) {
        for (int x = 0; x < grid; ++x) {
            const int baseX = static_cast<int>(std::floor(originX + static_cast<float>(x) * step));
            const int baseZ = static_cast<int>(std::floor(originZ + static_cast<float>(z) * step));
            constexpr int kOffset = 2;
            float sum = 0.0f;
            int count = 0;
            for (int dz = -kOffset; dz <= kOffset; dz += 2 * kOffset) {
                for (int dx = -kOffset; dx <= kOffset; dx += 2 * kOffset) {
                    Column column;
                    if (world.sample(baseX + dx, baseZ + dz, column)) {
                        sum += static_cast<float>(column.height);
                        ++count;
                    }
                }
            }
            float height = count > 0 ? sum / static_cast<float>(count) : waterY;
            // Keep the surface at or above the water plane, so a shore never
            // dips under the water sheet and z-fights with it.
            height = std::max(height, waterY);
            cornerY[static_cast<std::size_t>(z) * grid + x] = height;
        }
    }

    std::vector<Cell> cells(static_cast<std::size_t>(res) * res);
    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            const int sampleX = static_cast<int>(std::floor(originX + (static_cast<float>(x) + 0.5f) * step));
            const int sampleZ = static_cast<int>(std::floor(originZ + (static_cast<float>(z) + 0.5f) * step));
            Column column;
            if (!world.sample(sampleX, sampleZ, column)) column = {};

            const bool wet = column.height <= sea;
            const std::uint8_t topId = wet ? static_cast<std::uint8_t>(Water) : column.top;
            const std::uint8_t sideId = wet ? static_cast<std::uint8_t>(Sand) : column.side;
            const BlockStyle& topStyle = blocks.style(topId);
            const BlockStyle& sideStyle = blocks.style(sideId);

            Rgba colour = topStyle.tint;
            if (topStyle.tintByBiome) colour = modulate(colour, biomeTint(column.biome));
            Rgba sideColour = sideStyle.tint;
            if (sideStyle.tintByBiome) sideColour = modulate(sideColour, biomeTint(column.biome));

            Cell cell;
            cell.water = wet;
            cell.topTile = static_cast<std::uint16_t>(std::max(topStyle.topTile, 0));
            cell.sideTile = static_cast<std::uint16_t>(std::max(sideStyle.sideTile >= 0 ? sideStyle.sideTile
                                                                                       : topStyle.topTile,
                                                                        0));
            cell.color = colour.packed();
            cell.sideColor = sideColour.packed();
            cells[static_cast<std::size_t>(z) * res + x] = cell;
        }
    }

    auto addQuad = [&](Vec3 const& a, Vec3 const& b, Vec3 const& c, Vec3 const& d, float u0, float v0, float u1,
                       float v1, std::uint16_t tileId, std::uint32_t color, std::uint8_t shade) {
        const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
        const auto add = [&](Vec3 const& p, float u, float v) {
            LodVertex vertex;
            vertex.x = p.x;
            vertex.y = p.y;
            vertex.z = p.z;
            vertex.u = u;
            vertex.v = v;
            vertex.color = color;
            vertex.tile = tileId;
            vertex.shade = shade;
            mesh.vertices.push_back(vertex);
            mesh.bounds.expand(p);
        };
        add(a, u0, v0);
        add(b, u0, v1);
        add(c, u1, v1);
        add(d, u1, v0);
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 3);
    };

    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            const Cell& cell = cells[static_cast<std::size_t>(z) * res + x];
            const float x0 = originX + static_cast<float>(x) * step;
            const float x1 = x0 + step;
            const float z0 = originZ + static_cast<float>(z) * step;
            const float z1 = z0 + step;

            const float h00 = cornerY[static_cast<std::size_t>(z) * grid + x];
            const float h10 = cornerY[static_cast<std::size_t>(z) * grid + x + 1];
            const float h01 = cornerY[static_cast<std::size_t>(z + 1) * grid + x];
            const float h11 = cornerY[static_cast<std::size_t>(z + 1) * grid + x + 1];

            const float highest = std::max({h00, h10, h01, h11});
            const float lowest = std::min({h00, h10, h01, h11});
            // Steep cells show the side block (dirt, stone, sand). Flat cells
            // show the top block (grass, snow).
            const bool steep = !cell.water && highest - lowest > 1.75f;
            const std::uint16_t tileId = steep ? cell.sideTile : cell.topTile;
            const std::uint32_t color = steep ? cell.sideColor : cell.color;

            const float dx = h10 - h00;
            const float dz = h01 - h00;
            const float normalY = 1.0f / std::sqrt(1.0f + (dx * dx + dz * dz) / (step * step));
            const auto shade = static_cast<std::uint8_t>(
                std::clamp(170.0f + 85.0f * normalY, 120.0f, 255.0f));

            // One texture repeat per world block.
            addQuad({x0, h00, z0}, {x0, h01, z1}, {x1, h11, z1}, {x1, h10, z0}, x0, z0, x1, z1, tileId,
                    color,
                    cell.water ? static_cast<std::uint8_t>(210) : shade);
        }
    }

    // Skirts hide the small crack where a coarse tile meets a fine tile. They
    // also close the outer edge of the ring. Same-level neighbours share corner
    // heights, so their skirt is hidden inside the terrain.
    constexpr float kSkirtDepth = 6.0f;
    const auto borderCell = [&](int x, int z) -> Cell const& {
        return cells[static_cast<std::size_t>(std::clamp(z, 0, res - 1)) * res +
                     static_cast<std::size_t>(std::clamp(x, 0, res - 1))];
    };

    for (int i = 0; i < res; ++i) {
        const float a0 = static_cast<float>(i) * step;
        const float a1 = a0 + step;

        // West and east (constant X).
        const float westTop0 = cornerY[static_cast<std::size_t>(i) * grid + 0];
        const float westTop1 = cornerY[static_cast<std::size_t>(i + 1) * grid + 0];
        const Cell& west = borderCell(0, i);
        addQuad({originX, westTop0, originZ + a0}, {originX, westTop0 - kSkirtDepth, originZ + a0},
                {originX, westTop1 - kSkirtDepth, originZ + a1}, {originX, westTop1, originZ + a1},
                originZ + a0, westTop0, originZ + a1, westTop1 - kSkirtDepth, west.sideTile,
                west.sideColor, 175);

        const float eastTop0 = cornerY[static_cast<std::size_t>(i) * grid + res];
        const float eastTop1 = cornerY[static_cast<std::size_t>(i + 1) * grid + res];
        const Cell& east = borderCell(res - 1, i);
        addQuad({originX + tileBlocks, eastTop1, originZ + a1},
                {originX + tileBlocks, eastTop1 - kSkirtDepth, originZ + a1},
                {originX + tileBlocks, eastTop0 - kSkirtDepth, originZ + a0},
                {originX + tileBlocks, eastTop0, originZ + a0}, originZ + a1, eastTop1,
                originZ + a0, eastTop0 - kSkirtDepth, east.sideTile, east.sideColor, 165);

        // North and south (constant Z).
        const float northTop0 = cornerY[i];
        const float northTop1 = cornerY[i + 1];
        const Cell& north = borderCell(i, 0);
        addQuad({originX + a1, northTop1, originZ}, {originX + a1, northTop1 - kSkirtDepth, originZ},
                {originX + a0, northTop0 - kSkirtDepth, originZ}, {originX + a0, northTop0, originZ},
                originX + a1, northTop1, originX + a0, northTop0 - kSkirtDepth, north.sideTile,
                north.sideColor, 170);

        const float southTop0 = cornerY[static_cast<std::size_t>(res) * grid + i];
        const float southTop1 = cornerY[static_cast<std::size_t>(res) * grid + i + 1];
        const Cell& south = borderCell(i, res - 1);
        addQuad({originX + a0, southTop0, originZ + tileBlocks},
                {originX + a0, southTop0 - kSkirtDepth, originZ + tileBlocks},
                {originX + a1, southTop1 - kSkirtDepth, originZ + tileBlocks},
                {originX + a1, southTop1, originZ + tileBlocks}, originX + a0, southTop0,
                originX + a1, southTop1 - kSkirtDepth, south.sideTile, south.sideColor, 180);
    }

    // Texture ids must exist in the atlas; clamp instead of sampling tile 0.
    const int maxTile = std::max(atlas.tileCount() - 1, 0);
    for (auto& vertex : mesh.vertices) {
        vertex.tile = static_cast<std::uint16_t>(std::clamp(static_cast<int>(vertex.tile), 0, maxTile));
    }

    return mesh;
}

} // namespace dh
