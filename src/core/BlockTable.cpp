// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/BlockTable.hpp"

namespace dh {

BlockTable BlockTable::make(TextureAtlas const& atlas) {
    BlockTable table;

    auto set = [&](std::uint8_t id, char const* top, char const* side, Rgba tint = {255, 255, 255, 255},
                   bool biomeTint = false, bool water = false) {
        BlockStyle style;
        style.topTile = atlas.tileId(top);
        style.sideTile = atlas.tileId(side);
        style.tint = tint;
        style.tintByBiome = biomeTint;
        style.water = water;
        table.m_styles[static_cast<std::size_t>(id)] = style;
    };

    set(Water, "water", "sand", {255, 255, 255, 210}, false, true);
    set(Grass, "grass_top", "grass_side", {255, 255, 255, 255}, true);
    set(Stone, "stone", "stone");
    set(Sand, "sand", "sand");
    set(Snow, "snow", "snow");
    set(Dirt, "dirt", "dirt");
    set(Gravel, "gravel", "gravel");
    set(Log, "log_top", "log_side");
    set(Leaves, "leaves", "leaves", {255, 255, 255, 255}, true);
    set(Planks, "planks", "planks");
    set(Cobblestone, "cobblestone", "cobblestone");
    set(Ice, "ice", "ice", {255, 255, 255, 235});
    set(Clay, "clay", "clay");
    set(Deepslate, "deepslate", "deepslate");

    return table;
}

BlockStyle const& BlockTable::style(std::uint8_t id) const {
    static const BlockStyle fallback{};
    if (id >= m_styles.size()) return fallback;
    return m_styles[static_cast<std::size_t>(id)];
}

} // namespace dh
