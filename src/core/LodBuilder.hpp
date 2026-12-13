// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/LodConfig.hpp"
#include "core/LodMesh.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace dh {

// Priority build queue. Near tiles are built first, stale epochs are dropped
// and finished meshes wait in a small queue so the game thread never blocks.
class LodBuilder {
public:
    LodBuilder(IWorldSource const& world, BlockTable const& blocks, TextureAtlas const& atlas);
    ~LodBuilder();

    LodBuilder(LodBuilder const&) = delete;
    LodBuilder& operator=(LodBuilder const&) = delete;

    void start(int threads, LodConfig const& config);
    void stop();

    // Bumps the epoch and drops every queued task.
    std::uint64_t beginEpoch();
    void enqueue(LodTile const& tile, LodConfig const& config, std::uint64_t epoch);

    // Removes up to maxResults finished meshes of the current epoch.
    std::vector<LodMesh> collect(int maxResults, std::uint64_t epoch);

    [[nodiscard]] std::size_t queued() const;
    [[nodiscard]] std::size_t finished() const;
    [[nodiscard]] int activeWorkers() const { return m_active.load(std::memory_order_relaxed); }
    [[nodiscard]] bool running() const { return !m_workers.empty(); }

    [[nodiscard]] LodMesh buildNow(LodTile const& tile, LodConfig const& config) const;

private:
    struct Task {
        LodTile tile;
        LodConfig config;
        std::uint64_t epoch = 0;
    };

    struct TaskOrder {
        bool operator()(Task const& a, Task const& b) const {
            if (a.tile.distance != b.tile.distance) return a.tile.distance > b.tile.distance;
            return a.tile.key > b.tile.key;
        }
    };

    struct Finished {
        LodMesh mesh;
        std::uint64_t epoch = 0;
    };

    void workerLoop();

    IWorldSource const& m_world;
    BlockTable const& m_blocks;
    TextureAtlas const& m_atlas;

    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::priority_queue<Task, std::vector<Task>, TaskOrder> m_queue;
    std::deque<Finished> m_finished;
    std::vector<std::thread> m_workers;
    std::atomic<std::uint64_t> m_epoch{1};
    std::atomic<int> m_active{0};
    bool m_stop = false;
};

} // namespace dh
