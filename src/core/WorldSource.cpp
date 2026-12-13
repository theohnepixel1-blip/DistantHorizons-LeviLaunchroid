// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/WorldSource.hpp"

#include "core/BlockTable.hpp"

#include <algorithm>
#include <cmath>

namespace dh {
namespace {

std::uint32_t hash2(int x, int z, std::uint32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 0x27d4eb2du;
    h ^= static_cast<std::uint32_t>(z) * 0x165667b1u;
    h ^= seed;
    h ^= h >> 15;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    return h;
}

float hashUnit(int x, int z, std::uint32_t seed) {
    return static_cast<float>(hash2(x, z, seed) & 0xffffffu) / 16777215.0f;
}

float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

float valueNoise(float x, float z, std::uint32_t seed) {
    const int ix = static_cast<int>(std::floor(x));
    const int iz = static_cast<int>(std::floor(z));
    const float fx = smooth(x - static_cast<float>(ix));
    const float fz = smooth(z - static_cast<float>(iz));

    const float a = hashUnit(ix, iz, seed);
    const float b = hashUnit(ix + 1, iz, seed);
    const float c = hashUnit(ix, iz + 1, seed);
    const float d = hashUnit(ix + 1, iz + 1, seed);

    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fz);
}

float fbm(float x, float z, int octaves, std::uint32_t seed) {
    float value = 0.0f;
    float amplitude = 0.5f;
    float total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        value += valueNoise(x, z, seed + static_cast<std::uint32_t>(i) * 101u) * amplitude;
        total += amplitude;
        x *= 2.03f;
        z *= 2.03f;
        amplitude *= 0.5f;
    }
    return total > 0.0f ? value / total : 0.0f;
}

} // namespace

bool SyntheticWorld::sample(int blockX, int blockZ, Column& out) const {
    const float x = static_cast<float>(blockX);
    const float z = static_cast<float>(blockZ);

    const float continent = fbm(x * 0.0016f, z * 0.0016f, 4, m_seed);
    const float hills = fbm(x * 0.012f, z * 0.012f, 3, m_seed + 7u);
    const float ridgeBase = fbm(x * 0.0028f, z * 0.0028f, 3, m_seed + 19u);
    const float ridge = 1.0f - std::fabs(ridgeBase * 2.0f - 1.0f);

    int height = 58 + static_cast<int>(continent * 40.0f + hills * 9.0f + ridge * ridge * 28.0f);

    // A shallow, wide river valley close to the spawn area. A wide carve keeps
    // the LOD ring free of tall brown walls at the water edge.
    const float bend = fbm(x * 0.0009f, z * 0.0009f, 2, m_seed + 31u) * 9.0f;
    const float riverDistance = std::fabs(std::sin(z * 0.0011f + bend) * 230.0f - x);
    if (riverDistance < 46.0f) {
        height -= static_cast<int>((46.0f - riverDistance) * 0.32f);
    }

    const float temperature = fbm(x * 0.0007f, z * 0.0007f, 2, m_seed + 47u);
    std::uint8_t biome = 0;
    if (height > 112) {
        biome = 3;
    } else if (temperature > 0.62f) {
        biome = 2;
    } else if (temperature < 0.42f) {
        biome = 1;
    }

    if (height > maxY()) height = maxY();
    if (height < 24) height = 24;

    const int sea = seaLevel();
    out.biome = biome;

    if (height <= sea) {
        out.height = sea;
        out.top = Water;
        out.side = Sand;
        return true;
    }

    if (height <= sea + 2) {
        out.height = height;
        out.top = Sand;
        out.side = Sand;
        return true;
    }

    if (height > 118 || biome == 3) {
        out.height = height;
        out.top = Snow;
        out.side = Stone;
        return true;
    }

    if (height > 104) {
        out.height = height;
        out.top = Stone;
        out.side = Stone;
        return true;
    }

    if (biome == 2) {
        out.height = height;
        out.top = Sand;
        out.side = Sand;
        return true;
    }

    out.height = height;
    out.top = Grass;
    out.side = Dirt;
    return true;
}

} // namespace dh
