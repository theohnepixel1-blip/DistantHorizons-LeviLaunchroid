// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/TextureAtlas.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include <stb_image.h>

namespace dh {
namespace {

std::uint32_t hash2(int x, int y, std::uint32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 0x27d4eb2du;
    h ^= static_cast<std::uint32_t>(y) * 0x165667b1u;
    h ^= seed;
    h ^= h >> 15;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    return h;
}

float noise2(int x, int y, std::uint32_t seed) {
    return static_cast<float>(hash2(x, y, seed) & 0xffffu) / 65535.0f;
}

Rgba shade(Rgba c, float factor) {
    auto ch = [&](std::uint8_t v) {
        return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(v * factor)), 0, 255));
    };
    return {ch(c.r), ch(c.g), ch(c.b), c.a};
}

} // namespace

TextureAtlas::TextureAtlas(int tilesPerRow)
    : m_tilesPerRow(std::clamp(tilesPerRow, 1, 32)), m_size(this->m_tilesPerRow * kTilePixels) {
    m_base.assign(static_cast<std::size_t>(m_size) * m_size * 4, 0);
}

bool TextureAtlas::addTile(std::string name, std::uint8_t const* rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0 || name.empty()) return false;

    auto it = m_byName.find(name);
    int id = 0;
    if (it != m_byName.end()) {
        id = it->second;
    } else {
        const int capacity = m_tilesPerRow * m_tilesPerRow;
        if (static_cast<int>(m_tiles.size()) >= capacity) return false;
        id = static_cast<int>(m_tiles.size());
        AtlasTile tile;
        tile.name = name;
        tile.id = id;
        tile.pixelX = (id % m_tilesPerRow) * kTilePixels;
        tile.pixelY = (id / m_tilesPerRow) * kTilePixels;
        m_tiles.push_back(std::move(tile));
        m_byName[name] = id;
    }

    resetTile(id, rgba, width, height);
    return true;
}

void TextureAtlas::resetTile(int id, std::uint8_t const* rgba, int width, int height) {
    auto& tile = m_tiles[static_cast<std::size_t>(id)];
    std::uint64_t r = 0, g = 0, b = 0, a = 0;

    for (int y = 0; y < kTilePixels; ++y) {
        const int sy = std::clamp(y * height / kTilePixels, 0, height - 1);
        for (int x = 0; x < kTilePixels; ++x) {
            const int sx = std::clamp(x * width / kTilePixels, 0, width - 1);
            const std::uint8_t* src = rgba + (static_cast<std::size_t>(sy) * width + sx) * 4;
            std::uint8_t* dst = m_base.data() +
                                (static_cast<std::size_t>(tile.pixelY + y) * m_size + tile.pixelX + x) * 4;
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
            r += src[0];
            g += src[1];
            b += src[2];
            a += src[3];
        }
    }

    constexpr std::uint64_t count = kTilePixels * kTilePixels;
    tile.average = {static_cast<std::uint8_t>(r / count), static_cast<std::uint8_t>(g / count),
                    static_cast<std::uint8_t>(b / count), static_cast<std::uint8_t>(a / count)};
}

int TextureAtlas::loadDirectory(std::filesystem::path const& directory) {
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) return 0;

    std::vector<std::filesystem::path> files;
    for (auto const& entry : std::filesystem::directory_iterator(directory, error)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".png") continue;
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());

    int loaded = 0;
    for (auto const& file : files) {
        int width = 0, height = 0, channels = 0;
        stbi_uc* pixels = stbi_load(file.string().c_str(), &width, &height, &channels, STBI_rgb_alpha);
        if (!pixels) continue;
        if (addTile(file.stem().string(), pixels, width, height)) ++loaded;
        stbi_image_free(pixels);
    }
    return loaded;
}

void TextureAtlas::buildMips() {
    m_mips.clear();
    if (m_tiles.empty()) return;

    m_mips.push_back(m_base);
    int size = m_size;
    while (size > 1) {
        const int next = size / 2;
        std::vector<std::uint8_t> level(static_cast<std::size_t>(next) * next * 4);
        std::uint8_t const* src = m_mips.back().data();

        for (int y = 0; y < next; ++y) {
            for (int x = 0; x < next; ++x) {
                int sum[4] = {0, 0, 0, 0};
                for (int dy = 0; dy < 2; ++dy) {
                    for (int dx = 0; dx < 2; ++dx) {
                        const std::size_t i = (static_cast<std::size_t>(y * 2 + dy) * size + x * 2 + dx) * 4;
                        for (int c = 0; c < 4; ++c) sum[c] += src[i + c];
                    }
                }
                const std::size_t o = (static_cast<std::size_t>(y) * next + x) * 4;
                for (int c = 0; c < 4; ++c) level[o + c] = static_cast<std::uint8_t>(sum[c] / 4);
            }
        }
        m_mips.push_back(std::move(level));
        size = next;
    }
}

bool TextureAtlas::hasTile(std::string_view name) const {
    return m_byName.find(std::string(name)) != m_byName.end();
}

int TextureAtlas::tileId(std::string_view name) const {
    auto it = m_byName.find(std::string(name));
    return it == m_byName.end() ? -1 : it->second;
}

AtlasTile const* TextureAtlas::tile(int id) const {
    if (id < 0 || id >= static_cast<int>(m_tiles.size())) return nullptr;
    return &m_tiles[static_cast<std::size_t>(id)];
}

std::uint8_t const* TextureAtlas::mipData(int level) const {
    if (level < 0 || level >= static_cast<int>(m_mips.size())) return nullptr;
    return m_mips[static_cast<std::size_t>(level)].data();
}

int TextureAtlas::mipSize(int level) const {
    if (level < 0 || level >= static_cast<int>(m_mips.size())) return 0;
    return std::max(1, m_size >> level);
}

float TextureAtlas::u0(int id) const {
    auto const* t = tile(id);
    return t ? (t->pixelX + 0.5f) / static_cast<float>(m_size) : 0.0f;
}

float TextureAtlas::v0(int id) const {
    auto const* t = tile(id);
    return t ? (t->pixelY + 0.5f) / static_cast<float>(m_size) : 0.0f;
}

float TextureAtlas::u1(int id) const {
    auto const* t = tile(id);
    return t ? (t->pixelX + kTilePixels - 0.5f) / static_cast<float>(m_size) : 0.0f;
}

float TextureAtlas::v1(int id) const {
    auto const* t = tile(id);
    return t ? (t->pixelY + kTilePixels - 0.5f) / static_cast<float>(m_size) : 0.0f;
}

TextureAtlas TextureAtlas::makeDefault() {
    TextureAtlas atlas(16);

    struct Spec {
        char const* name;
        Rgba base;
        Rgba accent;
        std::uint32_t seed;
        int style; // 0 noise, 1 grass side, 2 planks, 3 log, 4 leaves, 5 water
    };

    const std::array<Spec, 16> specs{{
        {"grass_top", {106, 170, 64, 255}, {126, 190, 74, 255}, 11, 0},
        {"grass_side", {122, 98, 66, 255}, {106, 170, 64, 255}, 12, 1},
        {"dirt", {122, 98, 66, 255}, {96, 76, 52, 255}, 13, 0},
        {"stone", {128, 128, 128, 255}, {104, 104, 108, 255}, 14, 0},
        {"cobblestone", {112, 112, 112, 255}, {84, 84, 88, 255}, 15, 0},
        {"sand", {222, 208, 156, 255}, {200, 184, 132, 255}, 16, 0},
        {"gravel", {134, 128, 126, 255}, {104, 100, 100, 255}, 17, 0},
        {"snow", {240, 246, 250, 255}, {216, 226, 236, 255}, 18, 0},
        {"ice", {150, 196, 232, 235}, {128, 178, 220, 235}, 19, 5},
        {"water", {54, 104, 196, 190}, {42, 86, 170, 190}, 20, 5},
        {"log_side", {96, 72, 44, 255}, {70, 52, 32, 255}, 21, 3},
        {"log_top", {168, 132, 82, 255}, {128, 96, 58, 255}, 22, 2},
        {"leaves", {62, 124, 48, 255}, {42, 96, 36, 255}, 23, 4},
        {"planks", {162, 128, 78, 255}, {134, 102, 60, 255}, 24, 2},
        {"clay", {156, 162, 172, 255}, {136, 142, 154, 255}, 25, 0},
        {"deepslate", {72, 74, 78, 255}, {54, 56, 60, 255}, 26, 0},
    }};

    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kTilePixels) * kTilePixels * 4);

    for (auto const& spec : specs) {
        for (int y = 0; y < kTilePixels; ++y) {
            for (int x = 0; x < kTilePixels; ++x) {
                Rgba colour = spec.base;
                if (spec.style == 1) {
                    colour = y < 4 ? spec.accent : spec.base;
                    if (y < 4 && y == 0) colour = shade(spec.accent, 1.06f);
                }

                float amount = noise2(x, y, spec.seed);
                if (spec.style == 2) {
                    amount = (y % 5 == 0) ? 0.0f : 0.45f + 0.3f * noise2(x, y / 5, spec.seed);
                } else if (spec.style == 3) {
                    amount = noise2(x / 2, y, spec.seed);
                } else if (spec.style == 4) {
                    amount = noise2(x / 2, y / 2, spec.seed);
                    if (amount > 0.86f) colour = shade(spec.base, 0.62f);
                } else if (spec.style == 5) {
                    amount = 0.5f + 0.5f * std::sin((x + y) * 0.9f + noise2(x, y, spec.seed) * 2.0f);
                }

                const float factor = 0.86f + amount * 0.28f;
                const Rgba finalColour = shade(colour, factor);
                const std::size_t i = (static_cast<std::size_t>(y) * kTilePixels + x) * 4;
                pixels[i + 0] = finalColour.r;
                pixels[i + 1] = finalColour.g;
                pixels[i + 2] = finalColour.b;
                pixels[i + 3] = finalColour.a;
            }
        }
        atlas.addTile(spec.name, pixels.data(), kTilePixels, kTilePixels);
    }

    atlas.buildMips();
    return atlas;
}

} // namespace dh
