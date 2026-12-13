// Distant Horizons for LeviLaunchroid
// Copyright (C) 2026 theohnepixel1-blip
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace dh {

inline constexpr float kPi = 3.14159265358979323846f;

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    constexpr Vec3 operator+(Vec3 const& o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 const& o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    constexpr Vec3& operator+=(Vec3 const& o) { x += o.x; y += o.y; z += o.z; return *this; }
};

constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }

inline Vec3 normalize(Vec3 v) {
    const float len = length(v);
    return len > 1e-6f ? v / len : Vec3{0.0f, 0.0f, 0.0f};
}

constexpr float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
constexpr float lerpf(float a, float b, float t) { return a + (b - a) * t; }

struct Aabb {
    Vec3 min;
    Vec3 max;
    bool valid = false;

    void expand(Vec3 p) {
        if (!valid) {
            min = p;
            max = p;
            valid = true;
            return;
        }
        min.x = std::min(min.x, p.x);
        min.y = std::min(min.y, p.y);
        min.z = std::min(min.z, p.z);
        max.x = std::max(max.x, p.x);
        max.y = std::max(max.y, p.y);
        max.z = std::max(max.z, p.z);
    }

    [[nodiscard]] Vec3 center() const { return (min + max) * 0.5f; }

    [[nodiscard]] float distanceSqXZ(Vec3 p) const {
        const float dx = std::max({min.x - p.x, 0.0f, p.x - max.x});
        const float dz = std::max({min.z - p.z, 0.0f, p.z - max.z});
        return dx * dx + dz * dz;
    }
};

// Row-major 4x4 matrix, column-vector convention: clip = M * position.
struct Mat4 {
    std::array<float, 16> m{};

    static Mat4 identity() {
        Mat4 r;
        r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
        return r;
    }

    static Mat4 perspective(float fovYRadians, float aspect, float nearZ, float farZ) {
        Mat4 r;
        const float f = 1.0f / std::tan(fovYRadians * 0.5f);
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = (farZ + nearZ) / (nearZ - farZ);
        r.m[11] = (2.0f * farZ * nearZ) / (nearZ - farZ);
        r.m[14] = -1.0f;
        return r;
    }

    static Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
        const Vec3 f = normalize(target - eye);
        const Vec3 s = normalize(cross(f, up));
        const Vec3 u = cross(s, f);

        Mat4 r;
        r.m[0] = s.x; r.m[1] = s.y; r.m[2] = s.z;  r.m[3] = -dot(s, eye);
        r.m[4] = u.x; r.m[5] = u.y; r.m[6] = u.z;  r.m[7] = -dot(u, eye);
        r.m[8] = -f.x; r.m[9] = -f.y; r.m[10] = -f.z; r.m[11] = dot(f, eye);
        r.m[15] = 1.0f;
        return r;
    }

    [[nodiscard]] Mat4 operator*(Mat4 const& o) const {
        Mat4 r;
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 4; ++col) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    sum += m[row * 4 + k] * o.m[k * 4 + col];
                }
                r.m[row * 4 + col] = sum;
            }
        }
        return r;
    }

    // Returns the projected point. w is written to the last argument.
    [[nodiscard]] Vec3 transformPoint(Vec3 p, float& w) const {
        const float x = m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3];
        const float y = m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7];
        const float z = m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11];
        w = m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15];
        return {x, y, z};
    }
};

struct Plane {
    Vec3 n;
    float d = 0.0f;

    void normalize() {
        const float len = length(n);
        if (len > 1e-6f) {
            n = n / len;
            d /= len;
        }
    }

    [[nodiscard]] float distance(Vec3 p) const { return dot(n, p) + d; }
};

struct Frustum {
    std::array<Plane, 6> planes;

    static Frustum fromMatrix(Mat4 const& vp) {
        Frustum f;
        const float* m = vp.m.data();
        auto row = [&](int r) { return Vec3{m[r * 4 + 0], m[r * 4 + 1], m[r * 4 + 2]}; };

        auto make = [&](Vec3 const& normal, float d) {
            Plane p;
            p.n = normal;
            p.d = d;
            p.normalize();
            return p;
        };

        // Plane d is the fourth component of the combined row, not the
        // translation term of the row itself: row3.w is m[15].
        f.planes[0] = make(row(3) + row(0), m[15] + m[3]); // left
        f.planes[1] = make(row(3) - row(0), m[15] - m[3]); // right
        f.planes[2] = make(row(3) + row(1), m[15] + m[7]); // bottom
        f.planes[3] = make(row(3) - row(1), m[15] - m[7]); // top
        f.planes[4] = make(row(3) + row(2), m[15] + m[11]); // near
        f.planes[5] = make(row(3) - row(2), m[15] - m[11]); // far
        return f;
    }

    [[nodiscard]] bool intersects(Aabb const& box) const {
        if (!box.valid) return false;
        for (auto const& p : planes) {
            const Vec3 positive{
                p.n.x >= 0.0f ? box.max.x : box.min.x,
                p.n.y >= 0.0f ? box.max.y : box.min.y,
                p.n.z >= 0.0f ? box.max.z : box.min.z,
            };
            if (p.distance(positive) < 0.0f) return false;
        }
        return true;
    }
};

struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    constexpr std::uint32_t packed() const {
        return (static_cast<std::uint32_t>(a) << 24) | (static_cast<std::uint32_t>(b) << 16) |
               (static_cast<std::uint32_t>(g) << 8) | static_cast<std::uint32_t>(r);
    }
};

} // namespace dh
