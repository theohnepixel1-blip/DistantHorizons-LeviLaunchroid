// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/LodConfig.hpp"
#include "core/LodEngine.hpp"

#include <string>

namespace dh {

struct SelfTestReport {
    LodStats stats;
    double buildMs = 0.0;
    bool ok = false;
    std::string message;
};

// Builds a full LOD ring against the synthetic world. On the phone this proves
// the builder, atlas and config wiring without touching the game renderer.
[[nodiscard]] SelfTestReport runSelfTest(LodConfig const& config);

} // namespace dh
