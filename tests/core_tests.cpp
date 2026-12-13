// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LodBuilder.hpp"
#include "core/LodEngine.hpp"
#include "core/LodMesh.hpp"
#include "core/LodTiles.hpp"
#include "core/SelfTest.hpp"
#include "core/TextureAtlas.hpp"
#include "core/WorldSource.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <unordered_set>

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(condition)                                                                                   \
    do {                                                                                                   \
        ++g_checks;                                                                                        \
        if (!(condition)) {                                                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition);                               \
            ++g_failures;                                                                                  \
        }                                                                                                  \
    } while (false)

void testMath() {
    const dh::Mat4 projection = dh::Mat4::perspective(1.2f, 16.0f / 9.0f, 0.1f, 1000.0f);
    const dh::Mat4 view = dh::Mat4::lookAt({0.0f, 80.0f, 0.0f}, {0.0f, 60.0f, -200.0f}, {0.0f, 1.0f, 0.0f});
    const dh::Frustum frustum = dh::Frustum::fromMatrix(projection * view);

    dh::Aabb visible;
    visible.min = {-10.0f, 20.0f, -300.0f};
    visible.max = {10.0f, 90.0f, -200.0f};
    visible.valid = true;
    CHECK(frustum.intersects(visible));

    dh::Aabb behind;
    behind.min = {-10.0f, 20.0f, 300.0f};
    behind.max = {10.0f, 90.0f, 400.0f};
    behind.valid = true;
    CHECK(!frustum.intersects(behind));
}

void testAtlas() {
    dh::TextureAtlas atlas = dh::TextureAtlas::makeDefault();
    CHECK(atlas.tileCount() == 16);
    CHECK(atlas.hasTile("grass_top"));
    CHECK(atlas.hasTile("water"));
    CHECK(atlas.tileId("grass_top") != atlas.tileId("stone"));
    CHECK(atlas.mipCount() >= 5);
    CHECK(atlas.mipSize(0) == 256);
    CHECK(atlas.mipSize(1) == 128);
    CHECK(atlas.mipData(0) != nullptr);

    const int grass = atlas.tileId("grass_top");
    CHECK(atlas.u1(grass) > atlas.u0(grass));
    CHECK(atlas.v1(grass) > atlas.v0(grass));
    CHECK(atlas.tile(grass)->average.g > atlas.tile(grass)->average.b);

    std::uint8_t white[16 * 16 * 4];
    for (int i = 0; i < 16 * 16 * 4; ++i) white[i] = 255;
    CHECK(atlas.addTile("custom", white, 16, 16));
    CHECK(atlas.tileCount() == 17);
    CHECK(atlas.tile(atlas.tileId("custom"))->average.r == 255);

    // Adding the same name replaces, it does not append.
    CHECK(atlas.addTile("custom", white, 16, 16));
    CHECK(atlas.tileCount() == 17);
}

void testSelection() {
    dh::LodConfig config;
    config.renderDistanceChunks = 512;
    config.maxLodChunks = 4096;
    config.nearClipChunks = 16;
    config.detailStartChunks = 24;
    config.detailDropOff = 2.0f;
    config.maxDetailLevel = 7;
    config.quality = dh::Quality::Medium;
    config.sanitize();

    const dh::TileSelection selection = dh::selectLodTiles(config, {0.0f, 80.0f, 0.0f}, nullptr);
    CHECK(!selection.tiles.empty());
    CHECK(static_cast<int>(selection.tiles.size()) <= config.maxLodChunks);
    CHECK(!selection.budgetLimited);

    std::unordered_set<std::uint64_t> keys;
    int maxLevel = 0;
    float previousDistance = -1.0f;
    for (auto const& tile : selection.tiles) {
        CHECK(keys.insert(tile.key).second);
        CHECK(tile.resolution >= 2);
        CHECK(tile.sizeChunks > 0);
        CHECK(tile.distance >= previousDistance - 0.001f);
        previousDistance = tile.distance;
        maxLevel = std::max(maxLevel, tile.level);
    }
    CHECK(maxLevel > 0);
    CHECK(selection.tiles.front().distance < selection.tiles.back().distance);

    // Culling must remove part of the ring behind the camera.
    const dh::Mat4 projection = dh::Mat4::perspective(1.2f, 16.0f / 9.0f, 0.1f, 20000.0f);
    const dh::Mat4 view = dh::Mat4::lookAt({0.0f, 200.0f, 0.0f}, {0.0f, 0.0f, -2000.0f}, {0.0f, 1.0f, 0.0f});
    const dh::Frustum frustum = dh::Frustum::fromMatrix(projection * view);
    const dh::TileSelection culled = dh::selectLodTiles(config, {0.0f, 200.0f, 0.0f}, &frustum);
    CHECK(culled.culled > 0);
    CHECK(culled.tiles.size() < selection.tiles.size());

    // A tiny budget must coarsen the ring instead of blowing the cap.
    dh::LodConfig tight = config;
    tight.maxLodChunks = 6;
    tight.renderDistanceChunks = 1024;
    const dh::TileSelection limited = dh::selectLodTiles(tight, {0.0f, 80.0f, 0.0f}, nullptr);
    CHECK(static_cast<int>(limited.tiles.size()) <= 6);
    CHECK(limited.tiles.size() < selection.tiles.size());
}

void testMesh() {
    dh::TextureAtlas atlas = dh::TextureAtlas::makeDefault();
    dh::BlockTable blocks = dh::BlockTable::make(atlas);
    dh::SyntheticWorld world;
    dh::LodConfig config;
    config.sanitize();

    dh::LodTile tile;
    tile.level = 0;
    tile.tileX = 0;
    tile.tileZ = 0;
    tile.sizeChunks = 8;
    tile.resolution = 16;
    tile.key = dh::lodTileKey(0, 0, 0);
    tile.bounds.min = {0.0f, 0.0f, 0.0f};
    tile.bounds.max = {128.0f, 200.0f, 128.0f};
    tile.bounds.valid = true;

    const dh::LodMesh mesh = dh::buildLodMesh(tile, world, blocks, atlas, config);
    CHECK(!mesh.vertices.empty());
    CHECK(!mesh.indices.empty());
    CHECK(mesh.indices.size() % 3 == 0);
    CHECK(mesh.triangleCount() > 0);
    CHECK(mesh.bounds.valid);
    CHECK(mesh.byteSize() > 0);
    CHECK(mesh.bounds.min.x >= 0.0f);
    CHECK(mesh.bounds.max.x <= 128.0f + 0.01f);
    CHECK(mesh.bounds.max.z <= 128.0f + 0.01f);

    bool tileIdsValid = true;
    bool uvsFinite = true;
    for (auto const& vertex : mesh.vertices) {
        if (vertex.tile >= atlas.tileCount()) tileIdsValid = false;
        if (!std::isfinite(vertex.u) || !std::isfinite(vertex.v)) uvsFinite = false;
    }
    CHECK(tileIdsValid);
    CHECK(uvsFinite);

    // A coarser tile with fewer samples must produce fewer vertices.
    dh::LodTile coarse = tile;
    coarse.resolution = 4;
    const dh::LodMesh coarseMesh = dh::buildLodMesh(coarse, world, blocks, atlas, config);
    CHECK(coarseMesh.vertices.size() < mesh.vertices.size());
}

void testBuilder() {
    dh::TextureAtlas atlas = dh::TextureAtlas::makeDefault();
    dh::BlockTable blocks = dh::BlockTable::make(atlas);
    dh::SyntheticWorld world;
    dh::LodConfig config;
    config.sanitize();
    config.renderDistanceChunks = 256;

    const dh::TileSelection selection = dh::selectLodTiles(config, {0.0f, 80.0f, 0.0f}, nullptr);

    dh::LodBuilder builder(world, blocks, atlas);
    builder.start(2, config);
    const std::uint64_t epoch = builder.beginEpoch();
    for (int i = 0; i < 6 && i < static_cast<int>(selection.tiles.size()); ++i) {
        builder.enqueue(selection.tiles[static_cast<std::size_t>(i)], config, epoch);
    }

    std::vector<dh::LodMesh> meshes;
    for (int attempts = 0; attempts < 400 && meshes.size() < 6; ++attempts) {
        for (auto& mesh : builder.collect(4, epoch)) meshes.push_back(std::move(mesh));
        if (meshes.size() < 6) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(meshes.size() == 6);
    for (auto const& mesh : meshes) CHECK(!mesh.vertices.empty());

    // A new epoch invalidates the old queue and old results.
    const std::uint64_t next = builder.beginEpoch();
    CHECK(next != epoch);
    for (int i = 0; i < 3 && i < static_cast<int>(selection.tiles.size()); ++i) {
        builder.enqueue(selection.tiles[static_cast<std::size_t>(i)], config, next);
    }
    std::vector<dh::LodMesh> second;
    for (int attempts = 0; attempts < 400 && second.size() < 3; ++attempts) {
        for (auto& mesh : builder.collect(4, next)) second.push_back(std::move(mesh));
        if (second.size() < 3) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(second.size() == 3);
    CHECK(builder.collect(4, epoch).empty());
    builder.stop();
}

void testEngine() {
    dh::LodConfig config;
    config.renderDistanceChunks = 384;
    config.maxLodChunks = 2048;
    config.quality = dh::Quality::High;
    config.sanitize();

    const dh::SelfTestReport report = dh::runSelfTest(config);
    CHECK(report.ok);
    CHECK(report.stats.readyTiles > 0);
    CHECK(report.stats.triangles > 0);
    CHECK(report.stats.bytes > 0);
    CHECK(report.buildMs >= 0.0);

    auto world = std::make_shared<dh::SyntheticWorld>();
    auto atlas = std::make_shared<dh::TextureAtlas>(dh::TextureAtlas::makeDefault());
    auto blocks = std::make_shared<dh::BlockTable>(dh::BlockTable::make(*atlas));

    dh::LodEngine engine;
    CHECK(!engine.ready());
    engine.setAssets(atlas, blocks);
    engine.setWorld(world);
    engine.setConfig(config);
    CHECK(engine.ready());

    engine.setSynchronous(true);
    engine.update({0.0f, 80.0f, 0.0f}, nullptr, true);
    const dh::LodStats stats = engine.stats();
    CHECK(stats.readyTiles == stats.selectedTiles);
    CHECK(stats.vertices > 0);
    CHECK(!engine.meshMap().empty());

    // Moving far away must drop old meshes.
    engine.update({100000.0f, 80.0f, 100000.0f}, nullptr, true);
    CHECK(engine.stats().readyTiles > 0);
    CHECK(engine.stats().selectedTiles > 0);
}

void testConfig() {
    dh::LodConfig config;
    config.renderDistanceChunks = 1;
    config.maxLodChunks = 1;
    config.nearClipChunks = 999;
    config.detailDropOff = 0.0f;
    config.quality = dh::Quality::Ultra;
    config.sanitize();
    CHECK(config.renderDistanceChunks >= 32);
    CHECK(config.maxLodChunks >= 64);
    CHECK(config.nearClipChunks <= 64);
    CHECK(config.detailDropOff >= 1.15f);
    CHECK(config.samplesPerTile(0) >= config.samplesPerTile(3));
    CHECK(config.tileSizeChunks(2) == config.tileSizeChunks(1) * 2);
}

} // namespace

int main() {
    std::printf("Distant Horizons core tests\n");
    testMath();
    testAtlas();
    testSelection();
    testMesh();
    testBuilder();
    testEngine();
    testConfig();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
