// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Offline software renderer for the LOD core. It uses the same selection,
// mesher and atlas as the Android mod, so the images show what the renderer
// will draw once the game hook is wired.
#include "core/BlockTable.hpp"
#include "core/LodEngine.hpp"
#include "core/TextureAtlas.hpp"
#include "core/WorldSource.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Options {
    int width = 1280;
    int height = 720;
    int distance = 512;
    int chunks = 4096;
    int nearClip = 2;
    int detailStart = 24;
    dh::Quality quality = dh::Quality::Medium;
    float x = 0.0f;
    float z = 0.0f;
    float eyeHeight = 96.0f;
    float yawDegrees = 28.0f;
    float pitchDegrees = -9.0f;
    float fovDegrees = 70.0f;
    bool fog = true;
    std::string textures;
    std::string out = "preview.png";
};

dh::Quality parseQuality(std::string const& value) {
    if (value == "low") return dh::Quality::Low;
    if (value == "high") return dh::Quality::High;
    if (value == "ultra") return dh::Quality::Ultra;
    return dh::Quality::Medium;
}

bool parse(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", name);
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--width") options.width = std::stoi(next("--width"));
        else if (arg == "--height") options.height = std::stoi(next("--height"));
        else if (arg == "--distance") options.distance = std::stoi(next("--distance"));
        else if (arg == "--chunks") options.chunks = std::stoi(next("--chunks"));
        else if (arg == "--near-clip") options.nearClip = std::stoi(next("--near-clip"));
        else if (arg == "--detail-start") options.detailStart = std::stoi(next("--detail-start"));
        else if (arg == "--quality") options.quality = parseQuality(next("--quality"));
        else if (arg == "--x") options.x = std::stof(next("--x"));
        else if (arg == "--z") options.z = std::stof(next("--z"));
        else if (arg == "--height-pos") options.eyeHeight = std::stof(next("--height-pos"));
        else if (arg == "--yaw") options.yawDegrees = std::stof(next("--yaw"));
        else if (arg == "--pitch") options.pitchDegrees = std::stof(next("--pitch"));
        else if (arg == "--fov") options.fovDegrees = std::stof(next("--fov"));
        else if (arg == "--textures") options.textures = next("--textures");
        else if (arg == "--out") options.out = next("--out");
        else if (arg == "--no-fog") options.fog = false;
        else {
            std::fprintf(stderr, "unknown option: %s\n", arg.c_str());
            return false;
        }
    }
    return options.width >= 64 && options.height >= 64;
}

struct ScreenVertex {
    float sx = 0.0f;
    float sy = 0.0f;
    float depth = 0.0f;
    float invW = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    std::uint32_t color = 0;
    int tile = 0;
    float shade = 1.0f;
};

inline float fract(float v) { return v - std::floor(v); }

dh::Rgba sampleAtlas(dh::TextureAtlas const& atlas, int tile, float u, float v, int mip) {
    auto const* info = atlas.tile(tile);
    if (!info) return {255, 0, 255, 255};

    // At mip 3 and below a tile is only a few pixels wide and the global mip
    // chain starts to blend neighbouring tiles. Use the tile's own average.
    if (mip >= 3 || mip >= atlas.mipCount() - 1) return info->average;

    const int size = atlas.mipSize(mip);
    std::uint8_t const* pixels = atlas.mipData(mip);
    if (!pixels) return info->average;

    const float tileScale = static_cast<float>(dh::TextureAtlas::kTilePixels) *
                            (static_cast<float>(size) / static_cast<float>(atlas.atlasSize()));
    const float x0 = static_cast<float>(info->pixelX) * (static_cast<float>(size) / atlas.atlasSize());
    const float y0 = static_cast<float>(info->pixelY) * (static_cast<float>(size) / atlas.atlasSize());
    const float x = x0 + fract(u) * tileScale;
    const float y = y0 + fract(v) * tileScale;

    const int ix = std::clamp(static_cast<int>(x), 0, size - 1);
    const int iy = std::clamp(static_cast<int>(y), 0, size - 1);
    const std::size_t index = (static_cast<std::size_t>(iy) * size + ix) * 4;
    return {pixels[index + 0], pixels[index + 1], pixels[index + 2], pixels[index + 3]};
}

void drawTriangle(std::vector<std::uint8_t>& colour, std::vector<float>& depth, int width, int height,
                  ScreenVertex const& a, ScreenVertex const& b, ScreenVertex const& c, dh::TextureAtlas const& atlas,
                  int mip, dh::Rgba fogColour, float fogStart, float fogEnd, bool transparentPass) {
    const float area = (b.sx - a.sx) * (c.sy - a.sy) - (b.sy - a.sy) * (c.sx - a.sx);
    if (std::fabs(area) < 0.6f) return;

    int minX = static_cast<int>(std::floor(std::min({a.sx, b.sx, c.sx})));
    int maxX = static_cast<int>(std::ceil(std::max({a.sx, b.sx, c.sx})));
    int minY = static_cast<int>(std::floor(std::min({a.sy, b.sy, c.sy})));
    int maxY = static_cast<int>(std::ceil(std::max({a.sy, b.sy, c.sy})));
    minX = std::clamp(minX, 0, width - 1);
    maxX = std::clamp(maxX, 0, width - 1);
    minY = std::clamp(minY, 0, height - 1);
    maxY = std::clamp(maxY, 0, height - 1);

    const float invArea = 1.0f / area;
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;

            const float w0 = ((b.sx - px) * (c.sy - py) - (b.sy - py) * (c.sx - px)) * invArea;
            const float w1 = ((c.sx - px) * (a.sy - py) - (c.sy - py) * (a.sx - px)) * invArea;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

            const float invW = a.invW * w0 + b.invW * w1 + c.invW * w2;
            if (invW <= 0.0f) continue;

            const std::size_t di = static_cast<std::size_t>(y) * width + x;
            if (!transparentPass) {
                if (invW <= depth[di]) continue;
                depth[di] = invW;
            } else if (depth[di] > 0.0f && invW < depth[di]) {
                continue;
            }

            const float u = (a.u * a.invW * w0 + b.u * b.invW * w1 + c.u * c.invW * w2) / invW;
            const float v = (a.v * a.invW * w0 + b.v * b.invW * w1 + c.v * c.invW * w2) / invW;

            dh::Rgba texel = sampleAtlas(atlas, a.tile, u, v, mip);
            const float shade = (a.shade * w0 + b.shade * w1 + c.shade * w2);
            float r = texel.r * shade;
            float g = texel.g * shade;
            float bl = texel.b * shade;

            std::uint8_t* dst = &colour[di * 3];
            if (transparentPass) {
                const float alpha = static_cast<float>(texel.a) / 255.0f * 0.85f;
                dst[0] = static_cast<std::uint8_t>(std::clamp(r * alpha + dst[0] * (1.0f - alpha), 0.0f, 255.0f));
                dst[1] = static_cast<std::uint8_t>(std::clamp(g * alpha + dst[1] * (1.0f - alpha), 0.0f, 255.0f));
                dst[2] = static_cast<std::uint8_t>(std::clamp(bl * alpha + dst[2] * (1.0f - alpha), 0.0f, 255.0f));
            } else {
                dst[0] = static_cast<std::uint8_t>(std::clamp(r, 0.0f, 255.0f));
                dst[1] = static_cast<std::uint8_t>(std::clamp(g, 0.0f, 255.0f));
                dst[2] = static_cast<std::uint8_t>(std::clamp(bl, 0.0f, 255.0f));
            }

            if (transparentPass) {
                // Fog the water edge too.
                const float fogT = std::clamp((1.0f / invW - fogStart) / (fogEnd - fogStart), 0.0f, 1.0f);
                dst[0] = static_cast<std::uint8_t>(dh::lerpf(dst[0], fogColour.r, fogT * 0.85f));
                dst[1] = static_cast<std::uint8_t>(dh::lerpf(dst[1], fogColour.g, fogT * 0.85f));
                dst[2] = static_cast<std::uint8_t>(dh::lerpf(dst[2], fogColour.b, fogT * 0.85f));
            }
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    if (!parse(argc, argv, options)) return 2;

    auto atlas = std::make_shared<dh::TextureAtlas>(dh::TextureAtlas::makeDefault());
    if (!options.textures.empty()) {
        const int loaded = atlas->loadDirectory(options.textures);
        atlas->buildMips();
        std::printf("textures: %d png tiles loaded from %s\n", loaded, options.textures.c_str());
    }
    auto blocks = std::make_shared<dh::BlockTable>(dh::BlockTable::make(*atlas));
    auto world = std::make_shared<dh::SyntheticWorld>();

    dh::LodConfig config;
    config.renderDistanceChunks = options.distance;
    config.maxLodChunks = options.chunks;
    config.nearClipChunks = options.nearClip;
    config.detailStartChunks = options.detailStart;
    config.quality = options.quality;
    config.fogBlend = options.fog;
    config.sanitize();

    const float yaw = options.yawDegrees * dh::kPi / 180.0f;
    const float pitch = options.pitchDegrees * dh::kPi / 180.0f;
    const dh::Vec3 eye{options.x, options.eyeHeight, options.z};
    const dh::Vec3 forward{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                           -std::cos(yaw) * std::cos(pitch)};

    const float aspect = static_cast<float>(options.width) / static_cast<float>(options.height);
    const dh::Mat4 projection = dh::Mat4::perspective(options.fovDegrees * dh::kPi / 180.0f, aspect, 1.0f,
                                                      static_cast<float>(options.distance) * 16.0f * 2.2f);
    const dh::Mat4 view = dh::Mat4::lookAt(eye, eye + forward, {0.0f, 1.0f, 0.0f});
    const dh::Mat4 viewProjection = projection * view;
    const dh::Frustum frustum = dh::Frustum::fromMatrix(viewProjection);

    dh::LodEngine engine;
    engine.setAssets(atlas, blocks);
    engine.setWorld(world);
    engine.setConfig(config);
    engine.setSynchronous(true);

    const auto buildStart = std::chrono::steady_clock::now();
    engine.update(eye, &frustum, true);
    const double buildMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - buildStart).count();

    const dh::LodStats stats = engine.stats();
    std::printf("tiles=%d ready=%d culled=%d startLevel=%d vertices=%zu triangles=%zu build=%.1fms\n",
                stats.selectedTiles, stats.readyTiles, stats.culledTiles, stats.startLevel, stats.vertices,
                stats.triangles, buildMs);

    const int width = options.width;
    const int height = options.height;
    std::vector<std::uint8_t> colour(static_cast<std::size_t>(width) * height * 3);
    std::vector<float> depth(static_cast<std::size_t>(width) * height, 0.0f);

    // Sky: darker at the top, warm haze at the horizon.
    for (int y = 0; y < height; ++y) {
        const float t = static_cast<float>(y) / static_cast<float>(height - 1);
        const float r = dh::lerpf(88.0f, 198.0f, std::pow(t, 1.7f));
        const float g = dh::lerpf(132.0f, 214.0f, std::pow(t, 1.5f));
        const float b = dh::lerpf(196.0f, 232.0f, std::pow(t, 1.2f));
        for (int x = 0; x < width; ++x) {
            std::uint8_t* dst = &colour[(static_cast<std::size_t>(y) * width + x) * 3];
            dst[0] = static_cast<std::uint8_t>(r);
            dst[1] = static_cast<std::uint8_t>(g);
            dst[2] = static_cast<std::uint8_t>(b);
        }
    }

    const dh::Rgba fogColour{198, 214, 232, 255};
    const float fogEnd = static_cast<float>(options.distance) * 16.0f;
    const float fogStart = fogEnd * 0.62f;

    const auto renderStart = std::chrono::steady_clock::now();
    std::size_t drawnTriangles = 0;

    for (int pass = 0; pass < 2; ++pass) {
        const bool transparentPass = pass == 1;
        for (auto const& [key, mesh] : engine.meshMap()) {
            (void)key;
            const float distance = std::sqrt(mesh.bounds.distanceSqXZ(eye));
            int mip = 0;
            if (distance > 40.0f) mip = 1;
            if (distance > 110.0f) mip = 2;
            if (distance > 260.0f) mip = 3;
            if (distance > 560.0f) mip = 4;

            for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                dh::LodVertex const* vertices[3] = {
                    &mesh.vertices[mesh.indices[i]],
                    &mesh.vertices[mesh.indices[i + 1]],
                    &mesh.vertices[mesh.indices[i + 2]],
                };

                const std::uint32_t packed = vertices[0]->color;
                const bool water = ((packed >> 24) & 0xffu) < 250u;
                if (water != transparentPass) continue;

                ScreenVertex screen[3];
                bool valid = true;
                float centroidDistance = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const dh::Vec3 position{vertices[k]->x, vertices[k]->y, vertices[k]->z};
                    float w = 0.0f;
                    const dh::Vec3 clip = viewProjection.transformPoint(position, w);
                    if (w <= 0.05f) {
                        valid = false;
                        break;
                    }
                    const float invW = 1.0f / w;
                    screen[k].sx = (clip.x * invW * 0.5f + 0.5f) * static_cast<float>(width - 1);
                    screen[k].sy = (1.0f - (clip.y * invW * 0.5f + 0.5f)) * static_cast<float>(height - 1);
                    screen[k].depth = invW;
                    screen[k].invW = invW;
                    screen[k].u = vertices[k]->u;
                    screen[k].v = vertices[k]->v;
                    screen[k].color = packed;
                    screen[k].tile = vertices[k]->tile;
                    screen[k].shade = static_cast<float>(vertices[k]->shade) / 255.0f;
                    centroidDistance += distance;
                }
                if (!valid) continue;
                centroidDistance /= 3.0f;

                if (screen[0].sx < -4000.0f || screen[0].sx > static_cast<float>(width) + 4000.0f) continue;
                if (screen[0].sy < -4000.0f || screen[0].sy > static_cast<float>(height) + 4000.0f) continue;

                drawTriangle(colour, depth, width, height, screen[0], screen[1], screen[2], *atlas, mip,
                             fogColour, fogStart, fogEnd, transparentPass);
                ++drawnTriangles;
            }
        }
    }

    // Distance fog on opaque pixels, so the LOD edge melts into the sky.
    if (options.fog) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::size_t di = static_cast<std::size_t>(y) * width + x;
                if (depth[di] <= 0.0f) continue;
                const float worldDistance = 1.0f / depth[di];
                const float fogT = std::clamp((worldDistance - fogStart) / (fogEnd - fogStart), 0.0f, 1.0f);
                if (fogT <= 0.0f) continue;
                std::uint8_t* dst = &colour[di * 3];
                dst[0] = static_cast<std::uint8_t>(dh::lerpf(dst[0], fogColour.r, fogT));
                dst[1] = static_cast<std::uint8_t>(dh::lerpf(dst[1], fogColour.g, fogT));
                dst[2] = static_cast<std::uint8_t>(dh::lerpf(dst[2], fogColour.b, fogT));
            }
        }
    }

    const double renderMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - renderStart).count();

    if (!stbi_write_png(options.out.c_str(), width, height, 3, colour.data(), width * 3)) {
        std::fprintf(stderr, "could not write %s\n", options.out.c_str());
        return 1;
    }

    std::printf("drew %zu triangles in %.1fms -> %s\n", drawnTriangles, renderMs, options.out.c_str());
    return 0;
}
