// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LodEngine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace dh {

LodEngine::LodEngine() = default;
LodEngine::~LodEngine() = default;

void LodEngine::setWorld(std::shared_ptr<IWorldSource const> world) {
    m_world = std::move(world);
    rebuildBuilder();
}

void LodEngine::setAssets(std::shared_ptr<TextureAtlas const> atlas, std::shared_ptr<BlockTable const> blocks) {
    m_atlas = std::move(atlas);
    m_blocks = std::move(blocks);
    rebuildBuilder();
}

void LodEngine::setConfig(LodConfig const& config) {
    LodConfig copy = config;
    copy.sanitize();
    const bool threadsChanged = copy.buildThreads != m_config.buildThreads;
    m_config = copy;
    if (threadsChanged) rebuildBuilder();
    m_haveSelection = false;
}

void LodEngine::setSynchronous(bool synchronous) {
    m_synchronous = synchronous;
    if (m_synchronous) {
        if (m_builder) m_builder->stop();
    } else {
        rebuildBuilder();
    }
}

void LodEngine::rebuildBuilder() {
    if (m_builder) m_builder->stop();
    m_builder.reset();
    m_epoch = 1;
    m_meshes.clear();
    m_haveSelection = false;

    if (!m_world || !m_atlas || !m_blocks) return;

    m_builder = std::make_unique<LodBuilder>(*m_world, *m_blocks, *m_atlas);
    if (!m_synchronous) {
        m_builder->start(m_config.buildThreads, m_config);
        m_epoch = m_builder->beginEpoch();
    }
}

void LodEngine::clear() {
    m_meshes.clear();
    m_selection = {};
    m_haveSelection = false;
    if (m_builder) {
        m_epoch = m_builder->beginEpoch();
    }
}

void LodEngine::update(Vec3 cameraWorld, Frustum const* frustum, bool force) {
    if (!ready()) return;

    const float movedX = cameraWorld.x - m_lastCamera.x;
    const float movedZ = cameraWorld.z - m_lastCamera.z;
    const bool moved = movedX * movedX + movedZ * movedZ > 8.0f * 16.0f * 8.0f * 16.0f;

    if (force || !m_haveSelection || moved) {
        const auto start = std::chrono::steady_clock::now();
        m_selection = selectLodTiles(m_config, cameraWorld, frustum);
        m_lastSelectionMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        m_lastCamera = cameraWorld;
        m_haveSelection = true;

        if (!m_synchronous && m_builder) {
            m_epoch = m_builder->beginEpoch();
        }

        // Drop meshes that left the selection. This frees GPU memory as the
        // player walks; the rebuilt ring reappears a moment later.
        for (auto it = m_meshes.begin(); it != m_meshes.end();) {
            const bool selected = std::any_of(m_selection.tiles.begin(), m_selection.tiles.end(),
                                              [&](LodTile const& tile) { return tile.key == it->first; });
            if (!selected) {
                it = m_meshes.erase(it);
            } else {
                ++it;
            }
        }
    }

    if (m_synchronous) {
        buildMissingSynchronously();
        return;
    }

    if (!m_builder) return;

    // Queue missing tiles, nearest first. Do not flood the queue while the
    // upload side is behind.
    const int maxInFlight = std::max(m_config.maxPendingUploads, 8);
    for (LodTile const& tile : m_selection.tiles) {
        if (static_cast<int>(m_builder->queued()) >= maxInFlight) break;
        if (m_meshes.find(tile.key) != m_meshes.end()) continue;
        m_builder->enqueue(tile, m_config, m_epoch);
    }

    for (LodMesh& mesh : m_builder->collect(m_config.maxUploadsPerUpdate, m_epoch)) {
        const std::uint64_t key = mesh.key;
        m_meshes[key] = std::move(mesh);
    }
}

void LodEngine::buildMissingSynchronously() {
    for (LodTile const& tile : m_selection.tiles) {
        if (m_meshes.find(tile.key) != m_meshes.end()) continue;
        if (!m_builder) return;
        LodMesh mesh = m_builder->buildNow(tile, m_config);
        const std::uint64_t key = tile.key;
        m_meshes[key] = std::move(mesh);
    }
}

LodStats LodEngine::stats() const {
    LodStats stats;
    stats.selectedTiles = static_cast<int>(m_selection.tiles.size());
    stats.readyTiles = static_cast<int>(m_meshes.size());
    stats.queuedTiles = m_builder ? static_cast<int>(m_builder->queued()) : 0;
    stats.finishedWaiting = m_builder ? static_cast<int>(m_builder->finished()) : 0;
    stats.culledTiles = m_selection.culled;
    stats.startLevel = m_selection.startLevel;
    stats.budgetLimited = m_selection.budgetLimited;
    stats.lastSelectionMs = m_lastSelectionMs;

    for (auto const& [key, mesh] : m_meshes) {
        (void)key;
        stats.vertices += mesh.vertices.size();
        stats.triangles += mesh.triangleCount();
        stats.bytes += mesh.byteSize();
    }
    return stats;
}

} // namespace dh
