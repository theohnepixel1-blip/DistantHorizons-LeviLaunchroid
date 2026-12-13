// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LodBuilder.hpp"

#include <algorithm>

namespace dh {

LodBuilder::LodBuilder(IWorldSource const& world, BlockTable const& blocks, TextureAtlas const& atlas)
    : m_world(world), m_blocks(blocks), m_atlas(atlas) {}

LodBuilder::~LodBuilder() { stop(); }

void LodBuilder::start(int threads, LodConfig const& config) {
    stop();

    if (threads <= 0) {
        const unsigned hardware = std::thread::hardware_concurrency();
        threads = std::max(1, std::min(4, static_cast<int>(hardware > 1 ? hardware - 1 : 1)));
    }
    threads = std::clamp(threads, 1, 8);

    {
        const std::lock_guard lock(m_mutex);
        m_stop = false;
    }
    m_epoch.fetch_add(1, std::memory_order_relaxed);

    m_workers.reserve(static_cast<std::size_t>(threads));
    for (int i = 0; i < threads; ++i) {
        m_workers.emplace_back([this] { workerLoop(); });
    }
    (void)config;
}

void LodBuilder::stop() {
    {
        const std::lock_guard lock(m_mutex);
        if (m_workers.empty()) return;
        m_stop = true;
        while (!m_queue.empty()) m_queue.pop();
    }
    m_cv.notify_all();
    for (auto& worker : m_workers) {
        if (worker.joinable()) worker.join();
    }
    m_workers.clear();
    m_stop = false;
}

std::uint64_t LodBuilder::beginEpoch() {
    const std::uint64_t next = m_epoch.fetch_add(1, std::memory_order_acq_rel) + 1;
    {
        const std::lock_guard lock(m_mutex);
        while (!m_queue.empty()) m_queue.pop();
        m_finished.clear();
    }
    m_cv.notify_all();
    return next;
}

void LodBuilder::enqueue(LodTile const& tile, LodConfig const& config, std::uint64_t epoch) {
    {
        const std::lock_guard lock(m_mutex);
        if (m_stop) return;
        if (m_queue.size() > 100000) return;
        m_queue.push(Task{tile, config, epoch});
    }
    m_cv.notify_one();
}

std::vector<LodMesh> LodBuilder::collect(int maxResults, std::uint64_t epoch) {
    std::vector<LodMesh> output;
    if (maxResults <= 0) return output;

    const std::lock_guard lock(m_mutex);
    while (!m_finished.empty() && static_cast<int>(output.size()) < maxResults) {
        Finished finished = std::move(m_finished.front());
        m_finished.pop_front();
        if (finished.epoch != epoch) continue;
        output.push_back(std::move(finished.mesh));
    }
    return output;
}

std::size_t LodBuilder::queued() const {
    const std::lock_guard lock(m_mutex);
    return m_queue.size();
}

std::size_t LodBuilder::finished() const {
    const std::lock_guard lock(m_mutex);
    return m_finished.size();
}

LodMesh LodBuilder::buildNow(LodTile const& tile, LodConfig const& config) const {
    return buildLodMesh(tile, m_world, m_blocks, m_atlas, config);
}

void LodBuilder::workerLoop() {
    for (;;) {
        Task task;
        {
            std::unique_lock lock(m_mutex);
            m_cv.wait(lock, [this] { return m_stop || !m_queue.empty(); });
            if (m_stop && m_queue.empty()) return;
            task = m_queue.top();
            m_queue.pop();
        }

        if (task.epoch != m_epoch.load(std::memory_order_acquire)) continue;

        m_active.fetch_add(1, std::memory_order_relaxed);
        LodMesh mesh = buildLodMesh(task.tile, m_world, m_blocks, m_atlas, task.config);
        m_active.fetch_sub(1, std::memory_order_relaxed);

        if (task.epoch != m_epoch.load(std::memory_order_acquire)) continue;

        {
            const std::lock_guard lock(m_mutex);
            m_finished.push_back(Finished{std::move(mesh), task.epoch});
        }
        m_cv.notify_all();
    }
}

} // namespace dh
