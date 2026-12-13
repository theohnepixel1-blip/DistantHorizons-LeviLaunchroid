// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LodMesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>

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
    float y = 0.0f;
    std::uint16_t topTile = 0;
    std::uint16_t sideTile = 0;
    std::uint32_t color = 0xffffffffu;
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

    std::vector<Cell> cells(static_cast<std::size_t>(grid) * grid);
    for (int zi = 0; zi < grid; ++zi) {
        for (int xi = 0; xi < grid; ++xi) {
            // Average four subsamples per cell. Without this every coarse cell
            // picks one spike and the LOD ring grows stair-step cliffs.
            Column column;
            const int worldX = static_cast<int>(std::floor(originX + static_cast<float>(xi) * step));
            const int worldZ = static_cast<int>(std::floor(originZ + static_cast<float>(zi) * step));
            float heightSum = 0.0f;
            std::uint8_t topBlock = Grass;
            std::uint8_t sideBlock = Dirt;
            std::uint8_t biome = 0;
            for (int sz = 0; sz < 2; ++sz) {
                for (int sx = 0; sx < 2; ++sx) {
                    Column sample;
                    const int sampleX = static_cast<int>(std::floor(originX + (static_cast<float>(xi) + 0.25f + 0.5f * sx) * step));
                    const int sampleZ = static_cast<int>(std::floor(originZ + (static_cast<float>(zi) + 0.25f + 0.5f * sz) * step));
                    if (!world.sample(sampleX, sampleZ, sample)) sample = {};
                    heightSum += static_cast<float>(sample.height);
                    if (sample.top != Water) {
                        topBlock = sample.top;
                        sideBlock = sample.side;
                        biome = sample.biome;
                    }
                }
            }
            if (!world.sample(worldX, worldZ, column)) column = {};
            // Snap to whole blocks. Sub-block averages would put a 2 cm wall on
            // every cell edge, which aliases into stripes at a distance.
            const float averageHeight = std::round(heightSum * 0.25f);
            const bool wet = averageHeight <= static_cast<float>(sea) + 0.05f;
            if (!wet && topBlock == Water) topBlock = Grass;

            const BlockStyle& style = blocks.style(wet ? Water : topBlock);
            Cell cell;
            cell.water = wet;
            cell.y = (wet ? static_cast<float>(sea) + 0.12f : averageHeight) + config.surfaceOffset;
            cell.topTile = static_cast<std::uint16_t>(std::max(style.topTile, 0));
            const BlockStyle& sideStyle = blocks.style(wet ? Sand : sideBlock);
            cell.sideTile = static_cast<std::uint16_t>(std::max(sideStyle.sideTile >= 0 ? sideStyle.sideTile : style.sideTile, 0));

            Rgba colour = style.tint;
            if (style.tintByBiome) colour = modulate(colour, biomeTint(biome));
            cell.color = colour.packed();
            cells[static_cast<std::size_t>(zi) * grid + xi] = cell;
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

    // Top faces, merged along +X while the surface stays identical.
    for (int z = 0; z < res; ++z) {
        int x = 0;
        while (x < res) {
            const Cell& first = cells[static_cast<std::size_t>(z) * grid + x];
            int end = x + 1;
            while (end < res) {
                const Cell& next = cells[static_cast<std::size_t>(z) * grid + end];
                if (next.y != first.y || next.topTile != first.topTile || next.color != first.color ||
                    next.water != first.water) {
                    break;
                }
                ++end;
            }

            const float x0 = originX + static_cast<float>(x) * step;
            const float x1 = originX + static_cast<float>(end) * step;
            const float z0 = originZ + static_cast<float>(z) * step;
            const float z1 = z0 + step;
            const std::uint8_t shade = first.water ? 210 : 255;

            // One atlas repeat per block: the shader takes fract(u), so the
            // unit here is blocks, not texels.
            addQuad({x0, first.y, z0}, {x0, first.y, z1}, {x1, first.y, z1}, {x1, first.y, z0}, x0, z0, x1, z1,
                    first.topTile, first.color, shade);

            x = end;
        }
    }

    // Side skirts. Only the east and south edges of a cell are checked; the
    // shared edge is then emitted once by the higher cell.
    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            const Cell& cell = cells[static_cast<std::size_t>(z) * grid + x];
            if (cell.water) continue;

            const float x0 = originX + static_cast<float>(x) * step;
            const float x1 = x0 + step;
            const float z0 = originZ + static_cast<float>(z) * step;
            const float z1 = z0 + step;

            if (x + 1 < res) {
                const Cell& neighbour = cells[static_cast<std::size_t>(z) * grid + x + 1];
                if (neighbour.y < cell.y - 0.5f) {
                    // Facing +X.
                    addQuad({x1, neighbour.y, z0}, {x1, cell.y, z0}, {x1, cell.y, z1}, {x1, neighbour.y, z1}, z0,
                            neighbour.y, z1, cell.y, cell.sideTile, cell.color, 185);
                } else if (neighbour.y > cell.y + 0.5f) {
                    // The neighbour is higher: close the gap with a wall that
                    // faces back toward this cell (-X).
                    addQuad({x1, cell.y, z0}, {x1, cell.y, z1}, {x1, neighbour.y, z1}, {x1, neighbour.y, z0}, z0,
                            cell.y, z1, neighbour.y, neighbour.sideTile, neighbour.color, 180);
                }
            }

            if (z + 1 < res) {
                const Cell& neighbour = cells[static_cast<std::size_t>(z + 1) * grid + x];
                if (neighbour.y < cell.y - 0.5f) {
                    // Facing +Z.
                    addQuad({x0, neighbour.y, z1}, {x1, neighbour.y, z1}, {x1, cell.y, z1}, {x0, cell.y, z1}, x0,
                            neighbour.y, x1, cell.y, cell.sideTile, cell.color, 175);
                } else if (neighbour.y > cell.y + 0.5f) {
                    // Facing -Z.
                    addQuad({x0, cell.y, z1}, {x0, neighbour.y, z1}, {x1, neighbour.y, z1}, {x1, cell.y, z1}, x0,
                            cell.y, x1, neighbour.y, neighbour.sideTile, neighbour.color, 170);
                }
            }
        }
    }

    // Texture ids must exist in the atlas; clamp instead of sampling tile 0.
    const int maxTile = std::max(atlas.tileCount() - 1, 0);
    for (auto& vertex : mesh.vertices) {
        vertex.tile = static_cast<std::uint16_t>(std::clamp(static_cast<int>(vertex.tile), 0, maxTile));
    }

    return mesh;
}

} // namespace dh
