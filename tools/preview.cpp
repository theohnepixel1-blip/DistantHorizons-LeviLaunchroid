// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Offline preview: builds the real LOD tiles on the CPU and rasterizes them
// into a PNG. This is a development tool, not the in-game renderer. It uses the
// same mesher, atlas and quadtree as the mod so visual regressions show up here.
#include "core/LodConfig.hpp"
#include "core/LodEngine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <stb_image_write.h>

namespace {

constexpr int kWidth = 720;
constexpr int kHeight = 405;
constexpr float kFovY = 62.0f * 3.14159265f / 180.0f;
constexpr float kNear = 0.5f;
constexpr float kFar = 6000.0f;

struct Target {
    std::vector<std::uint8_t> color;
    std::vector<float> depth;

    Target() : color(static_cast<std::size_t>(kWidth) * kHeight * 3), depth(static_cast<std::size_t>(kWidth) * kHeight) {}
};

struct Projected {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
    float u = 0.0f;
    float v = 0.0f;
    std::uint32_t color = 0xffffffffu;
    std::uint16_t tile = 0;
    std::uint8_t shade = 255;
};

struct Vec4 {
    float x, y, z, w;
};

Vec4 mul(dh::Mat4 const& m, dh::Vec3 const& v, float w) {
    return {m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z + m.m[12] * w,
            m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z + m.m[13] * w,
            m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * w,
            m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * w};
}

Projected project(dh::Mat4 const& viewProjection, dh::LodVertex const& vertex) {
    const Vec4 clip = mul(viewProjection, {vertex.x, vertex.y, vertex.z}, 1.0f);
    Projected out;
    out.w = clip.w;
    out.z = clip.w > 0.0001f ? clip.z / clip.w : -1.0f;
    const float invW = std::fabs(clip.w) > 0.0001f ? 1.0f / clip.w : 0.0f;
    out.x = clip.x * invW;
    out.y = clip.y * invW;
    out.u = vertex.u;
    out.v = vertex.v;
    out.color = vertex.color;
    out.tile = vertex.tile;
    out.shade = vertex.shade;
    return out;
}

Projected lerp(Projected const& a, Projected const& b, float t) {
    Projected out;
    out.x = a.x + (b.x - a.x) * t;
    out.y = a.y + (b.y - a.y) * t;
    out.z = a.z + (b.z - a.z) * t;
    out.w = a.w + (b.w - a.w) * t;
    out.u = a.u + (b.u - a.u) * t;
    out.v = a.v + (b.v - a.v) * t;
    out.color = a.color;
    out.tile = a.tile;
    out.shade = a.shade;
    return out;
}

void clipNear(std::array<Projected, 3> const& input, std::vector<Projected>& output) {
    output.clear();
    for (int i = 0; i < 3; ++i) {
        Projected const& a = input[static_cast<std::size_t>(i)];
        Projected const& b = input[static_cast<std::size_t>((i + 1) % 3)];
        const bool aIn = a.z >= -1.0f && a.w > 0.0f;
        const bool bIn = b.z >= -1.0f && b.w > 0.0f;
        if (aIn) output.push_back(a);
        if (aIn != bIn) {
            const float dz = b.z - a.z;
            const float t = std::fabs(dz) > 1e-6f ? (-1.0f - a.z) / dz : 0.0f;
            output.push_back(lerp(a, b, t));
        }
    }
}

void putPixel(Target& target, int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b, float depth) {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
    const std::size_t i = static_cast<std::size_t>(y) * kWidth + x;
    if (depth >= target.depth[i]) return;
    target.depth[i] = depth;
    target.color[i * 3 + 0] = r;
    target.color[i * 3 + 1] = g;
    target.color[i * 3 + 2] = b;
}

void rasterize(Target& target, std::array<Projected, 3> const& clip, dh::TextureAtlas const& atlas,
               float nearClipWorld) {
    std::vector<Projected> polygon;
    clipNear(clip, polygon);
    if (polygon.size() < 3) return;

    const float worldWidth = 2.0f * nearClipWorld * std::tan(kFovY * 0.5f);
    const float atlasScale = static_cast<float>(atlas.size());

    for (std::size_t t = 1; t + 1 < polygon.size(); ++t) {
        Projected const& p0 = polygon[0];
        Projected const& p1 = polygon[t];
        Projected const& p2 = polygon[t + 1];

        float sx0 = (p0.x * 0.5f + 0.5f) * kWidth;
        float sy0 = (1.0f - (p0.y * 0.5f + 0.5f)) * kHeight;
        float sx1 = (p1.x * 0.5f + 0.5f) * kWidth;
        float sy1 = (1.0f - (p1.y * 0.5f + 0.5f)) * kHeight;
        float sx2 = (p2.x * 0.5f + 0.5f) * kWidth;
        float sy2 = (1.0f - (p2.y * 0.5f + 0.5f)) * kHeight;

        const float area = (sx1 - sx0) * (sy2 - sy0) - (sx2 - sx0) * (sy1 - sy0);
        if (std::fabs(area) < 1e-5f) continue;

        int minX = std::max(0, static_cast<int>(std::floor(std::min({sx0, sx1, sx2}))));
        int maxX = std::min(kWidth - 1, static_cast<int>(std::ceil(std::max({sx0, sx1, sx2}))));
        int minY = std::max(0, static_cast<int>(std::floor(std::min({sy0, sy1, sy2}))));
        int maxY = std::min(kHeight - 1, static_cast<int>(std::ceil(std::max({sy0, sy1, sy2}))));
        if (minX > maxX || minY > maxY) continue;

        std::array<float, 9> uv{static_cast<float>(p0.tile), p0.u, p0.v, static_cast<float>(p1.tile), p1.u,
                                p1.v, static_cast<float>(p2.tile), p2.u, p2.v};

        for (int y = minY; y <= maxY; ++y) {
            const float py = static_cast<float>(y) + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float w0 = ((sx1 - px) * (sy2 - py) - (sx2 - px) * (sy1 - py)) / area;
                const float w1 = ((sx2 - px) * (sy0 - py) - (sx0 - px) * (sy2 - py)) / area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < -0.0001f || w1 < -0.0001f || w2 < -0.0001f) continue;

                const float tileF = w0 * uv[0] + w1 * uv[3] + w2 * uv[6];
                const float u = w0 * uv[1] + w1 * uv[4] + w2 * uv[7];
                const float v = w0 * uv[2] + w1 * uv[5] + w2 * uv[8];
                const float depth = w0 * p0.z + w1 * p1.z + w2 * p2.z;

                dh::AtlasTile const* tile = atlas.tile(static_cast<int>(std::lround(tileF)));
                if (!tile) continue;

                // One texture repeat per block. LOD cells span many blocks, so
                // fract() tiles the atlas instead of stretching one texel strip.
                const float bu = u - std::floor(u);
                const float bv = v - std::floor(v);
                const int tx = tile->pixelX + std::clamp(static_cast<int>(bu * dh::TextureAtlas::kTilePixels),
                                                        0, dh::TextureAtlas::kTilePixels - 1);
                const int ty = tile->pixelY + std::clamp(static_cast<int>(bv * dh::TextureAtlas::kTilePixels),
                                                        0, dh::TextureAtlas::kTilePixels - 1);
                const std::size_t ti = (static_cast<std::size_t>(ty) * atlas.size() + tx) * 4;
                const std::uint8_t* texel = atlas.data() + ti;

                const std::uint32_t color = p0.color;
                const float texR = texel[0] / 255.0f;
                const float texG = texel[1] / 255.0f;
                const float texB = texel[2] / 255.0f;
                const float tintR = static_cast<float>((color >> 24) & 0xFF) / 255.0f;
                const float tintG = static_cast<float>((color >> 16) & 0xFF) / 255.0f;
                const float tintB = static_cast<float>((color >> 8) & 0xFF) / 255.0f;
                const float shade = p0.shade / 255.0f;

                const float fog = std::clamp((p0.w - nearClipWorld) / (kFar - nearClipWorld), 0.0f, 1.0f);
                const float fogAmount = std::pow(fog, 0.55f) * 0.92f;
                const float r = texR * tintR * shade * (1.0f - fogAmount) + 0.56f * fogAmount;
                const float g = texG * tintG * shade * (1.0f - fogAmount) + 0.72f * fogAmount;
                const float b = texB * tintB * shade * (1.0f - fogAmount) + 0.93f * fogAmount;

                const float sizeWorld = (2.0f * std::tan(kFovY * 0.5f)) / kHeight * p0.w;
                const float coverage = std::clamp((sizeWorld / worldWidth) * atlasScale * 0.85f, 0.0f, 1.0f);

                const auto toByte = [](float value) {
                    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f);
                };

                std::uint8_t outR = texel[0];
                std::uint8_t outG = texel[1];
                std::uint8_t outB = texel[2];
                if (coverage < 0.999f) {
                    outR = toByte(texel[0] / 255.0f * (1.0f - coverage) + r * coverage);
                    outG = toByte(texel[1] / 255.0f * (1.0f - coverage) + g * coverage);
                    outB = toByte(texel[2] / 255.0f * (1.0f - coverage) + b * coverage);
                }
                putPixel(target, x, y, outR, outG, outB, depth);
            }
        }
    }
}

void drawSky(Target& target) {
    for (int y = 0; y < kHeight; ++y) {
        const float t = static_cast<float>(y) / kHeight;
        const float horizon = std::clamp(1.0f - std::fabs(t - 0.42f) * 3.4f, 0.0f, 1.0f);
        for (int x = 0; x < kWidth; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * kWidth + x;
            target.depth[i] = 1.0f;
            const float r = 0.28f + 0.26f * horizon;
            const float g = 0.52f + 0.24f * horizon;
            const float b = 0.78f + 0.12f * horizon;
            target.color[i * 3 + 0] = static_cast<std::uint8_t>(std::clamp(r, 0.0f, 1.0f) * 255.0f);
            target.color[i * 3 + 1] = static_cast<std::uint8_t>(std::clamp(g, 0.0f, 1.0f) * 255.0f);
            target.color[i * 3 + 2] = static_cast<std::uint8_t>(std::clamp(b, 0.0f, 1.0f) * 255.0f);
        }
    }
}

void drawMesh(Target& target, dh::Mat4 const& vp, dh::LodMesh const& mesh, dh::TextureAtlas const& atlas,
              float nearClipWorld) {
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        std::array<Projected, 3> triangle;
        for (int k = 0; k < 3; ++k) {
            triangle[static_cast<std::size_t>(k)] = project(vp, mesh.vertices[mesh.indices[i + k]]);
        }
        rasterize(target, triangle, atlas, nearClipWorld);
    }
}

std::unique_ptr<dh::IWorldSource> makeWorld(std::uint32_t seed) {
    return std::make_unique<dh::SyntheticWorld>(seed);
}

} // namespace

int main(int argc, char** argv) {
    std::string output = "preview.png";
    int chunks = 0;
    int quality = -1;
    float detailStart = -1.0f;
    float nearClipChunks = -1.0f;
    std::uint32_t seed = 1337;
    bool stats = false;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (arg == "-o" || arg == "--output") output = next();
        else if (arg == "-c" || arg == "--chunks") chunks = std::atoi(next().c_str());
        else if (arg == "-q" || arg == "--quality") quality = std::atoi(next().c_str());
        else if (arg == "-s" || arg == "--seed") seed = static_cast<std::uint32_t>(std::strtoul(next().c_str(), nullptr, 10));
        else if (arg == "--detail-start") detailStart = static_cast<float>(std::atof(next().c_str()));
        else if (arg == "--near-clip") nearClipChunks = static_cast<float>(std::atof(next().c_str()));
        else if (arg == "--stats") stats = true;
        else if (arg == "-h" || arg == "--help") {
            std::cout << "usage: dh_preview [-o out.png] [-c chunks] [-q 0..3] [--detail-start n] "
                         "[--near-clip n] [--seed n] [--stats]\n";
            return 0;
        }
    }

    dh::LodConfig config;
    if (chunks > 0) config.renderDistanceChunks = chunks;
    if (quality >= 0) config.quality = static_cast<dh::Quality>(std::clamp(quality, 0, 3));
    if (detailStart > 0.0f) config.detailStartChunks = static_cast<int>(detailStart);
    if (nearClipChunks >= 0.0f) config.nearClipChunks = static_cast<int>(nearClipChunks);
    config.sanitize();

    auto world = makeWorld(seed);
    auto atlas = std::make_shared<dh::TextureAtlas>(dh::TextureAtlas::makeDefault());
    auto blocks = std::make_shared<dh::BlockTable>(dh::BlockTable::make(*atlas));

    dh::LodEngine engine;
    engine.setAssets(atlas, blocks);
    engine.setWorld(std::shared_ptr<dh::IWorldSource const>(std::move(world)));
    engine.setConfig(config);
    engine.setSynchronous(true);

    const float sea = 62.0f;
    const dh::Vec3 camera{0.0f, sea + 26.0f, 0.0f};
    const dh::Vec3 forward{0.62f, -0.18f, 0.76f};
    engine.update(camera, nullptr, true);

    const auto eye = camera;
    const dh::Mat4 view = dh::lookAt(eye, {eye.x + forward.x, eye.y + forward.y, eye.z + forward.z}, {0, 1, 0});
    const dh::Mat4 vp = dh::perspective(kFovY, static_cast<float>(kWidth) / kHeight, kNear, kFar) * view;

    Target target;
    drawSky(target);

    dh::LodStats total;
    for (auto const& [key, mesh] : engine.meshes()) {
        (void)key;
        total.vertices += mesh.vertices.size();
        total.triangles += mesh.triangleCount();
        drawMesh(target, vp, mesh, *atlas, static_cast<float>(config.nearClipChunks) * 16.0f);
    }

    stbi_write_png(output.c_str(), kWidth, kHeight, 3, target.color.data(), kWidth * 3);
    if (stats) {
        std::cout << "tiles=" << engine.meshes().size() << " triangles=" << total.triangles
                  << " vertices=" << total.vertices << " selection_ms=" << engine.stats().lastSelectionMs << "\n";
    }
    std::cout << "wrote " << output << " (" << kWidth << "x" << kHeight << ")\n";
    return 0;
}
