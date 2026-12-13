// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/BlockTable.hpp"
#include "core/LodBuilder.hpp"
#include "core/LodConfig.hpp"
#include "core/LodTiles.hpp"
#include "core/TextureAtlas.hpp"
#include "core/WorldSource.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace dh {

struct LodStats {
    int selectedTiles = 0;
    int readyTiles = 0;
    int queuedTiles = 0;
    int finishedWaiting = 0;
    int culledTiles = 0;
    int startLevel = 0;
    bool budgetLimited = false;
    std::size_t vertices = 0;
    std::size_t triangles = 0;
    std::size_t bytes = 0;
    double lastSelectionMs = 0.0;
};

// Owns the LOD selection, the worker pool and the built meshes. The renderer
// only reads meshMap(); all heavy work happens off the game thread.
class LodEngine {
public:
    LodEngine();
    ~LodEngine();

    LodEngine(LodEngine const&) = delete;
    LodEngine& operator=(LodEngine const&) = delete;

    void setWorld(std::shared_ptr<IWorldSource const> world);
    void setAssets(std::shared_ptr<TextureAtlas const> atlas, std::shared_ptr<BlockTable const> blocks);
    void setConfig(LodConfig const& config);
    [[nodiscard]] LodConfig const& config() const { return m_config; }

    // Synchronous mode builds every missing tile inside update(). It is meant
    // for the preview tool and the in-game self test, not for gameplay.
    void setSynchronous(bool synchronous);
    [[nodiscard]] bool synchronous() const { return m_synchronous; }

    void update(Vec3 cameraWorld, Frustum const* frustum, bool force = false);
    void clear();

    [[nodiscard]] std::unordered_map<std::uint64_t, LodMesh> const& meshMap() const { return m_meshes; }
    [[nodiscard]] std::vector<LodTile> const& tiles() const { return m_selection.tiles; }
    [[nodiscard]] LodStats stats() const;
    [[nodiscard]] bool ready() const { return m_world && m_atlas && m_blocks; }

private:
    void rebuildBuilder();
    void buildMissingSynchronously();

    std::shared_ptr<IWorldSource const> m_world;
    std::shared_ptr<TextureAtlas const> m_atlas;
    std::shared_ptr<BlockTable const> m_blocks;
    std::unique_ptr<LodBuilder> m_builder;
    LodConfig m_config;
    TileSelection m_selection;
    std::unordered_map<std::uint64_t, LodMesh> m_meshes;
    std::uint64_t m_epoch = 1;
    Vec3 m_lastCamera{};
    bool m_synchronous = false;
    bool m_haveSelection = false;
    double m_lastSelectionMs = 0.0;
};

} // namespace dh
