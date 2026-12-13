// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LodConfig.hpp"
#include "core/SelfTest.hpp"
#include "core/TextureAtlas.hpp"

#include <pl/Mod.hpp>
#include <pl/ModMenu.hpp>
#include <pl/memory/Signature.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Verified against libminecraftpe.so 1.26.70.03_RC2 (unique match at RVA
// 0xAD43EC4 with tools/scan_signatures.py). The pattern comes from the
// MIT-licensed BedrockTools table. This build only resolves it on request;
// it does not install a detour yet.
constexpr char kRenderLevelSignature[] =
    "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 "
    "? ? ? 91 57 D0 3B D5 F3 03 00 AA";

char const* qualityName(int quality) {
    switch (quality) {
        case 0: return "Low";
        case 2: return "High";
        case 3: return "Ultra";
        default: return "Medium";
    }
}

bool isOn(std::string_view value) { return value == "true" || value == "1"; }

} // namespace

class DhMod {
public:
    static DhMod& instance() {
        static DhMod mod;
        return mod;
    }

    DhMod() : mSelf(*ll::mod::NativeMod::current()) {}

    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return mSelf; }

    bool load() {
        auto& self = getSelf();
        self.getLogger().info("load: begin");
        std::error_code error;
        std::filesystem::create_directories(self.getConfigDir(), error);

        loadConfig();

        m_atlas = std::make_shared<dh::TextureAtlas>(dh::TextureAtlas::makeDefault());
        const int loaded = m_atlas->loadDirectory(self.getResourceDir() / "textures" / "blocks");
        m_atlas->buildMips();

        self.getLogger().info("load: config={} resources={}", self.getConfigDir().string(),
                              self.getResourceDir().string());
        self.getLogger().info("Distant Horizons {} loaded: {} texture tiles ({} from resources), {} threads",
                              self.getVersion(), m_atlas->tileCount(), loaded, m_config.buildThreads);
        m_status = "ready (renderer hook not attached)";
        self.getLogger().info("load: end");
        return true;
    }

    bool enable() {
        getSelf().getLogger().info("enable: begin");
        registerSettings();
        getSelf().getLogger().info("enable: settings={}", m_settingsRegistered);
        registerHud();
        getSelf().getLogger().info("enable: hud={}", m_hudRegistered);
        updateHud();
        getSelf().getLogger().info("enable: end");
        return true;
    }

    bool disable() {
        if (m_hudRegistered) {
            pl::modmenu::unregisterModule("distant_horizons.hud");
            m_hudRegistered = false;
        }
        if (m_settingsRegistered) {
            pl::modmenu::unregisterModule("distant_horizons.settings");
            m_settingsRegistered = false;
        }
        return true;
    }

    bool unload() { return true; }

private:
    void loadConfig() {
        const auto path = getSelf().getConfigDir() / "config.json";
        nlohmann::json json;
        std::ifstream input(path);
        if (input) {
            try {
                input >> json;
            } catch (std::exception const& error) {
                getSelf().getLogger().warn("Could not read config: {}", error.what());
                json = nlohmann::json::object();
            }
        }

        auto number = [&](char const* key, double fallback) {
            return json.contains(key) && json[key].is_number() ? json[key].get<double>() : fallback;
        };
        auto boolean = [&](char const* key, bool fallback) {
            return json.contains(key) && json[key].is_boolean() ? json[key].get<bool>() : fallback;
        };

        dh::LodConfig config;
        config.renderDistanceChunks = static_cast<int>(number("renderDistanceChunks", config.renderDistanceChunks));
        config.maxLodChunks = static_cast<int>(number("maxLodChunks", config.maxLodChunks));
        config.nearClipChunks = static_cast<int>(number("nearClipChunks", config.nearClipChunks));
        config.detailStartChunks = static_cast<int>(number("detailStartChunks", config.detailStartChunks));
        config.detailDropOff = static_cast<float>(number("detailDropOff", config.detailDropOff));
        config.maxDetailLevel = static_cast<int>(number("maxDetailLevel", config.maxDetailLevel));
        config.baseTileChunks = static_cast<int>(number("baseTileChunks", config.baseTileChunks));
        config.buildThreads = static_cast<int>(number("buildThreads", config.buildThreads));
        config.maxUploadsPerUpdate = static_cast<int>(number("maxUploadsPerUpdate", config.maxUploadsPerUpdate));
        config.fogBlend = boolean("fogBlend", config.fogBlend);
        config.frustumCulling = boolean("frustumCulling", config.frustumCulling);
        config.quality = static_cast<dh::Quality>(std::clamp(static_cast<int>(number("quality", 1)), 0, 3));
        config.sanitize();
        m_config = config;
        saveConfig();
    }

    void saveConfig() const {
        nlohmann::json json;
        json["version"] = 1;
        json["renderDistanceChunks"] = m_config.renderDistanceChunks;
        json["maxLodChunks"] = m_config.maxLodChunks;
        json["nearClipChunks"] = m_config.nearClipChunks;
        json["detailStartChunks"] = m_config.detailStartChunks;
        json["detailDropOff"] = m_config.detailDropOff;
        json["maxDetailLevel"] = m_config.maxDetailLevel;
        json["baseTileChunks"] = m_config.baseTileChunks;
        json["quality"] = static_cast<int>(m_config.quality);
        json["buildThreads"] = m_config.buildThreads;
        json["maxUploadsPerUpdate"] = m_config.maxUploadsPerUpdate;
        json["fogBlend"] = m_config.fogBlend;
        json["frustumCulling"] = m_config.frustumCulling;

        std::ofstream output(getSelf().getConfigDir() / "config.json", std::ios::trunc);
        if (output) output << json.dump(4) << '\n';
    }

    void registerSettings() {
        if (m_settingsRegistered) return;

        m_settingsRegistered =
            pl::modmenu::ModuleBuilder("distant_horizons.settings", "Distant Horizons")
                .modId(getSelf().getId())
                .description("Distance-based LOD terrain. Settings apply the next time LODs are built.")
                .defaultEnabled(true)
                .config("renderDistance", "LOD distance (chunks)", pl::modmenu::ConfigType::SliderInt,
                        std::to_string(m_config.renderDistanceChunks), "32", "4096")
                .config("maxLodChunks", "Max LOD tiles", pl::modmenu::ConfigType::SliderInt,
                        std::to_string(m_config.maxLodChunks), "256", "20000")
                .config("quality", "Quality (0=low, 3=ultra)", pl::modmenu::ConfigType::SliderInt,
                        std::to_string(static_cast<int>(m_config.quality)), "0", "3")
                .config("threads", "Build threads", pl::modmenu::ConfigType::SliderInt,
                        std::to_string(m_config.buildThreads), "1", "6")
                .config("fog", "Blend into fog", pl::modmenu::ConfigType::Toggle, m_config.fogBlend ? "true" : "false")
                .config("culling", "Frustum culling", pl::modmenu::ConfigType::Toggle,
                        m_config.frustumCulling ? "true" : "false")
                // Preloader 0.2.2 has no button config type. A toggle that acts
                // only when it turns on is the supported way to run an action.
                .config("selfTest", "Run CPU self test", pl::modmenu::ConfigType::Toggle, "false")
                .config("checkRenderer", "Check render target", pl::modmenu::ConfigType::Toggle, "false")
                .onConfigChanged([this](std::string_view, std::string_view key, std::string_view value) {
                    onSettingChanged(key, value);
                })
                .registerModule();

        if (!m_settingsRegistered) {
            getSelf().getLogger().warn("Mod Menu rejected the settings module");
        }
    }

    void registerHud() {
        if (m_hudRegistered) return;
        m_hudRegistered =
            pl::modmenu::ModuleBuilder("distant_horizons.hud", "LOD Stats")
                .modId(getSelf().getId())
                .description("Status of the Distant Horizons LOD engine.")
                .defaultEnabled(true)
                .hideInHudEditor(true)
                .registerModule();
    }

    void probeRenderer() {
        if (m_probed) return;
        m_probed = true;
        try {
            const std::uintptr_t address = pl::memory::resolveSignature(kRenderLevelSignature, "libminecraftpe.so");
            if (address != 0) {
                getSelf().getLogger().info("RenderLevel signature resolved at {:#x}", address);
                m_rendererNote = "RenderLevel found; detour not attached";
            } else {
                getSelf().getLogger().warn("RenderLevel signature not found for this game build");
                m_rendererNote = "RenderLevel not found for this build";
            }
        } catch (std::exception const& error) {
            getSelf().getLogger().warn("Signature scan failed: {}", error.what());
            m_rendererNote = "signature scan failed";
        }
    }

    void onSettingChanged(std::string_view key, std::string_view value) {
        if (key == "selfTest") {
            if (isOn(value)) runSelfTest();
            return;
        }
        if (key == "checkRenderer") {
            if (isOn(value)) {
                probeRenderer();
                updateHud();
            }
            return;
        }

        try {
            if (key == "renderDistance") m_config.renderDistanceChunks = std::stoi(std::string(value));
            else if (key == "maxLodChunks") m_config.maxLodChunks = std::stoi(std::string(value));
            else if (key == "quality") m_config.quality = static_cast<dh::Quality>(std::stoi(std::string(value)));
            else if (key == "threads") m_config.buildThreads = std::stoi(std::string(value));
            else if (key == "fog") m_config.fogBlend = isOn(value);
            else if (key == "culling") m_config.frustumCulling = isOn(value);
            else return;
        } catch (std::exception const&) {
            return;
        }

        m_config.sanitize();
        saveConfig();
        updateHud();
    }

    void runSelfTest() {
        dh::LodConfig test = m_config;
        test.renderDistanceChunks = std::min(test.renderDistanceChunks, 384);
        test.maxLodChunks = std::min(test.maxLodChunks, 2048);
        test.buildThreads = 0;

        const dh::SelfTestReport report = dh::runSelfTest(test);
        m_status = report.ok ? "self test: " + std::to_string(report.stats.readyTiles) + " tiles, " +
                                   std::to_string(report.stats.triangles) + " tris, " +
                                   std::to_string(static_cast<int>(report.buildMs)) + " ms"
                             : "self test failed: " + report.message;
        getSelf().getLogger().info("{}", m_status);
        updateHud();
    }

    void updateHud() {
        if (!m_hudRegistered) return;

        const std::string line1 = "Distant Horizons " + getSelf().getVersion();
        const std::string line2 = "LODs: " + std::to_string(m_config.renderDistanceChunks) + " chunks | " +
                                  std::to_string(m_config.maxLodChunks) + " max tiles";
        const std::string line3 = "Quality: " + std::string(qualityName(static_cast<int>(m_config.quality))) +
                                  " | threads " + std::to_string(m_config.buildThreads);
        const std::string line4 = "GPU: " + m_rendererNote;
        const std::string line5 = m_status;

        const std::vector<pl::modmenu::DrawCommand> commands = {
            {.type = pl::modmenu::DrawCommandType::RectFilled, .x = 18.0f, .y = 76.0f, .w = 560.0f, .h = 112.0f,
             .color = 0x99000000u},
            {.type = pl::modmenu::DrawCommandType::Text, .x = 26.0f, .y = 82.0f, .w = 540.0f, .h = 18.0f,
             .color = 0xFFFFFFFFu, .size = 16.0f, .text = line1},
            {.type = pl::modmenu::DrawCommandType::Text, .x = 26.0f, .y = 102.0f, .w = 540.0f, .h = 16.0f,
             .color = 0xFFB8E0FFu, .size = 13.0f, .text = line2},
            {.type = pl::modmenu::DrawCommandType::Text, .x = 26.0f, .y = 120.0f, .w = 540.0f, .h = 16.0f,
             .color = 0xFFB8E0FFu, .size = 13.0f, .text = line3},
            {.type = pl::modmenu::DrawCommandType::Text, .x = 26.0f, .y = 138.0f, .w = 540.0f, .h = 16.0f,
             .color = 0xFFFFD28Au, .size = 13.0f, .text = line4},
            {.type = pl::modmenu::DrawCommandType::Text, .x = 26.0f, .y = 156.0f, .w = 540.0f, .h = 16.0f,
             .color = 0xFFB8FFB8u, .size = 13.0f, .text = line5},
        };
        pl::modmenu::submitDrawCommands("distant_horizons.hud", commands);
    }

    ll::mod::NativeMod& mSelf;
    std::shared_ptr<dh::TextureAtlas> m_atlas;
    dh::LodConfig m_config;
    bool m_settingsRegistered = false;
    bool m_hudRegistered = false;
    bool m_probed = false;
    std::string m_rendererNote = "not attached (see docs/HOOKS.md)";
    std::string m_status = "starting";
};

PL_REGISTER_MOD(DhMod, DhMod::instance())
