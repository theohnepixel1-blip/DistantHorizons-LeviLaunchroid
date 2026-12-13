// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Math.hpp"
#include "core/TextureAtlas.hpp"

#include <array>
#include <cstdint>

namespace dh {

enum BlockId : std::uint8_t {
    Air = 0,
    Water = 1,
    Grass = 2,
    Stone = 3,
    Sand = 4,
    Snow = 5,
    Dirt = 6,
    Gravel = 7,
    Log = 8,
    Leaves = 9,
    Planks = 10,
    Cobblestone = 11,
    Ice = 12,
    Clay = 13,
    Deepslate = 14,
    BlockIdCount = 15,
};

struct BlockStyle {
    int topTile = -1;
    int sideTile = -1;
    Rgba tint{255, 255, 255, 255};
    bool tintByBiome = false;
    bool water = false;
};

// Resolves block names to atlas tiles once, then the mesher only copies ids.
class BlockTable {
public:
    static BlockTable make(TextureAtlas const& atlas);

    [[nodiscard]] BlockStyle const& style(std::uint8_t id) const;

private:
    std::array<BlockStyle, 32> m_styles{};
};

} // namespace dh
