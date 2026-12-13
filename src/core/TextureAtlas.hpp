// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Math.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace dh {

struct AtlasTile {
    std::string name;
    int id = -1;
    int pixelX = 0;
    int pixelY = 0;
    int pixelSize = 16;
    Rgba average{};
};

// A 16x16-tile atlas with a full mip chain. Textures are packed per tile so a
// distant LOD keeps clean colour instead of turning to noise.
class TextureAtlas {
public:
    static constexpr int kTilePixels = 16;

    explicit TextureAtlas(int tilesPerRow = 16);

    // Replaces a tile with the same name, otherwise appends one.
    bool addTile(std::string name, std::uint8_t const* rgba, int width, int height);
    // Loads every .png in a folder as a named tile. Returns the number loaded.
    int loadDirectory(std::filesystem::path const& directory);
    void buildMips();

    [[nodiscard]] bool hasTile(std::string_view name) const;
    [[nodiscard]] int tileId(std::string_view name) const;
    [[nodiscard]] AtlasTile const* tile(int id) const;
    [[nodiscard]] int tileCount() const { return static_cast<int>(m_tiles.size()); }
    [[nodiscard]] int atlasSize() const { return m_size; }
    [[nodiscard]] int mipCount() const { return static_cast<int>(m_mips.size()); }
    [[nodiscard]] std::uint8_t const* mipData(int level) const;
    [[nodiscard]] int mipSize(int level) const;

    // Half-texel inset rectangle, in atlas UV space.
    [[nodiscard]] float u0(int id) const;
    [[nodiscard]] float v0(int id) const;
    [[nodiscard]] float u1(int id) const;
    [[nodiscard]] float v1(int id) const;

    static TextureAtlas makeDefault();

private:
    int m_tilesPerRow = 16;
    int m_size = 256;
    std::vector<std::uint8_t> m_base;
    std::vector<std::vector<std::uint8_t>> m_mips;
    std::vector<AtlasTile> m_tiles;
    std::unordered_map<std::string, int> m_byName;

    void resetTile(int id, std::uint8_t const* rgba, int width, int height);
};

} // namespace dh
