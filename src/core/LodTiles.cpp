// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LodTiles.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace dh {

std::uint64_t lodTileKey(int level, int tileX, int tileZ) {
    const std::uint64_t l = static_cast<std::uint64_t>(level) & 0xffu;
    const std::uint64_t x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(tileX)) & 0x0fffffffu;
    const std::uint64_t z = static_cast<std::uint64_t>(static_cast<std::uint32_t>(tileZ)) & 0x0fffffffu;
    return (l << 56) | (x << 28) | z;
}

int floorDiv(int value, int divisor) {
    if (divisor <= 0) return 0;
    const int q = value / divisor;
    const int r = value % divisor;
    return (r != 0 && ((r < 0) != (divisor < 0))) ? q - 1 : q;
}

namespace {

struct Node {
    int level = 0;
    int minX = 0;
    int minZ = 0;
};

struct Attempt {
    std::vector<LodTile> tiles;
    int culled = 0;
};

float farthestDistanceChunks(float cameraX, float cameraZ, float minX, float minZ, float maxX, float maxZ) {
    const float dx = std::max(std::fabs(cameraX - minX), std::fabs(cameraX - maxX));
    const float dz = std::max(std::fabs(cameraZ - minZ), std::fabs(cameraZ - maxZ));
    return std::sqrt(dx * dx + dz * dz);
}

Attempt buildAttempt(LodConfig const& config, Vec3 cameraWorld, Frustum const* frustum, float bias) {
    Attempt attempt;
    const float cameraChunkX = cameraWorld.x / 16.0f;
    const float cameraChunkZ = cameraWorld.z / 16.0f;
    const float dropOff = std::max(1.15f, config.detailDropOff);
    const int radius = config.renderDistanceChunks;

    const int rootSize = config.tileSizeChunks(config.maxDetailLevel);
    const int firstRootX = floorDiv(static_cast<int>(std::floor(cameraChunkX - static_cast<float>(radius))), rootSize);
    const int lastRootX = floorDiv(static_cast<int>(std::ceil(cameraChunkX + static_cast<float>(radius))), rootSize);
    const int firstRootZ = floorDiv(static_cast<int>(std::floor(cameraChunkZ - static_cast<float>(radius))), rootSize);
    const int lastRootZ = floorDiv(static_cast<int>(std::ceil(cameraChunkZ + static_cast<float>(radius))), rootSize);

    std::vector<Node> stack;
    // One root cell is not enough when the camera sits on a root border. Cover
    // the whole square around the camera with aligned roots instead.
    for (int rootZ = firstRootZ; rootZ <= lastRootZ; ++rootZ) {
        for (int rootX = firstRootX; rootX <= lastRootX; ++rootX) {
            stack.push_back(Node{config.maxDetailLevel, rootX * rootSize, rootZ * rootSize});
        }
    }
    std::unordered_set<std::uint64_t> seen;

    while (!stack.empty()) {
        const Node node = stack.back();
        stack.pop_back();

        const int size = config.tileSizeChunks(node.level);
        const Vec3 min{static_cast<float>(node.minX) * 16.0f, 0.0f, static_cast<float>(node.minZ) * 16.0f};
        const Vec3 max{static_cast<float>(node.minX + size) * 16.0f, 256.0f,
                       static_cast<float>(node.minZ + size) * 16.0f};

        const float dx = std::max({min.x - cameraWorld.x, 0.0f, cameraWorld.x - max.x});
        const float dz = std::max({min.z - cameraWorld.z, 0.0f, cameraWorld.z - max.z});
        const float nearest = std::sqrt(dx * dx + dz * dz) / 16.0f;
        const float farthest =
            farthestDistanceChunks(cameraChunkX, cameraChunkZ, static_cast<float>(node.minX),
                                   static_cast<float>(node.minZ), static_cast<float>(node.minX + size),
                                   static_cast<float>(node.minZ + size));

        if (farthest <= static_cast<float>(config.nearClipChunks)) continue;
        if (nearest > static_cast<float>(radius)) continue;

        Aabb nodeBounds;
        nodeBounds.min = min;
        nodeBounds.max = max;
        nodeBounds.valid = true;

        if (config.frustumCulling && frustum && !frustum->intersects(nodeBounds)) {
            ++attempt.culled;
            continue;
        }

        // Split while the node is close enough to deserve one level more
        // detail. Deeper nodes are always smaller, so the recursion produces a
        // gap-free cover with fewer and fewer triangles toward the horizon.
        const float threshold =
            node.level > 0 ? static_cast<float>(config.detailStartChunks) *
                                 std::pow(dropOff, static_cast<float>(node.level - 1)) / std::max(bias, 1.0f)
                           : 0.0f;

        if (node.level > 0 && nearest < threshold) {
            const int half = size / 2;
            stack.push_back(Node{node.level - 1, node.minX, node.minZ});
            stack.push_back(Node{node.level - 1, node.minX + half, node.minZ});
            stack.push_back(Node{node.level - 1, node.minX, node.minZ + half});
            stack.push_back(Node{node.level - 1, node.minX + half, node.minZ + half});
            continue;
        }

        const std::uint64_t key = lodTileKey(node.level, node.minX, node.minZ);
        if (!seen.insert(key).second) continue;

        LodTile tile;
        tile.level = node.level;
        tile.tileX = node.minX;
        tile.tileZ = node.minZ;
        tile.sizeChunks = size;
        tile.resolution = config.samplesPerTile(node.level);
        tile.distance = nearest;
        tile.bounds = nodeBounds;
        tile.key = key;
        attempt.tiles.push_back(tile);
    }

    std::sort(attempt.tiles.begin(), attempt.tiles.end(), [](LodTile const& a, LodTile const& b) {
        if (a.distance != b.distance) return a.distance < b.distance;
        return a.key < b.key;
    });
    return attempt;
}

} // namespace

TileSelection selectLodTiles(LodConfig const& config, Vec3 cameraWorld, Frustum const* frustum) {
    TileSelection result;
    if (config.renderDistanceChunks <= config.nearClipChunks || config.baseTileChunks <= 0) {
        return result;
    }

    LodConfig local = config;
    local.detailStartChunks = std::max(local.nearClipChunks, local.detailStartChunks);
    local.maxDetailLevel = std::max(local.maxDetailLevel, 0);

    Attempt best;
    float bias = 1.0f;
    for (int attemptIndex = 0; attemptIndex < 12; ++attemptIndex) {
        Attempt attempt = buildAttempt(local, cameraWorld, frustum, bias);
        best = std::move(attempt);
        if (static_cast<int>(best.tiles.size()) <= local.maxLodChunks) break;
        bias *= 1.55f;
    }

    if (static_cast<int>(best.tiles.size()) > local.maxLodChunks) {
        result.budgetLimited = true;
        best.tiles.resize(static_cast<std::size_t>(local.maxLodChunks));
    }

    int minLevel = local.maxDetailLevel;
    for (auto const& tile : best.tiles) minLevel = std::min(minLevel, tile.level);

    result.startLevel = best.tiles.empty() ? 0 : minLevel;
    result.culled = best.culled;
    result.tiles = std::move(best.tiles);
    return result;
}

} // namespace dh
