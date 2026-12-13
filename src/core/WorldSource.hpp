// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>

namespace dh {

struct Column {
    int height = 64;       // Top surface in blocks. Water columns use the sea level.
    std::uint8_t top = 0;  // BlockId for the top face.
    std::uint8_t side = 0; // BlockId for the side faces.
    std::uint8_t biome = 0;
};

// Read-only view of the world. The Android port will back this with level chunk
// data; the preview tool backs it with a generated landscape.
class IWorldSource {
public:
    virtual ~IWorldSource() = default;
    virtual bool sample(int blockX, int blockZ, Column& out) const = 0;
    [[nodiscard]] virtual int seaLevel() const = 0;
    [[nodiscard]] virtual int maxY() const = 0;
};

// Deterministic mixed landscape: plains, forests, a river and a snow ridge.
class SyntheticWorld final : public IWorldSource {
public:
    explicit SyntheticWorld(std::uint32_t seed = 0x5eed1234u) : m_seed(seed) {}

    bool sample(int blockX, int blockZ, Column& out) const override;
    [[nodiscard]] int seaLevel() const override { return 64; }
    [[nodiscard]] int maxY() const override { return 200; }

private:
    std::uint32_t m_seed = 0;
};

} // namespace dh
