// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/SelfTest.hpp"

#include <chrono>
#include <memory>

namespace dh {

SelfTestReport runSelfTest(LodConfig const& config) {
    SelfTestReport report;

    auto world = std::make_shared<SyntheticWorld>();
    auto atlas = std::make_shared<TextureAtlas>(TextureAtlas::makeDefault());
    auto blocks = std::make_shared<BlockTable>(BlockTable::make(*atlas));

    LodEngine engine;
    engine.setAssets(atlas, blocks);
    engine.setWorld(world);
    engine.setConfig(config);
    engine.setSynchronous(true);

    const Vec3 camera{0.0f, static_cast<float>(world->seaLevel()) + 12.0f, 0.0f};
    const auto start = std::chrono::steady_clock::now();
    engine.update(camera, nullptr, true);
    report.buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    report.stats = engine.stats();
    report.ok = report.stats.readyTiles > 0 && report.stats.triangles > 0;
    report.message = report.ok ? "LOD ring built" : "no LOD tiles were built";
    return report;
}

} // namespace dh
