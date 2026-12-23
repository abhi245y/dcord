// ps5-discord - Draws the themes' stock pictures: patterns in the theme's own colours.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Each pattern answers one question: which colour is the point (x, y)? y runs from 0 to 1 down
// the picture, x in the same unit. Everything random comes from the seed, so a picture never
// changes. They are drawn once, on a worker (art.cpp), and are ordinary textures after that.

#include "app/painter.hpp"

#include <algorithm>
#include <cmath>

namespace hui::app
{

namespace
{

constexpr float kPi = 3.14159265f;

struct Ink
{
    float r, g, b;
};

Ink mix(Ink a, Ink b, float k)
{
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
}

Ink lit(Ink c, float k) // brighter or darker, the same hue
{
    return {c.r * k, c.g * k, c.b * k};
}

float clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

float step(float a, float b, float v)
{
    v = clamp01((v - a) / (b - a));
    return v * v * (3.0f - 2.0f * v);
}

float fract(float v)
{
    return v - std::floor(v);
}

// The brush: what a pattern knows besides the point.
struct Brush
{
    Ink p[THEME_PAINTS]; // ground, low, mid, second, accent, light
    std::uint32_t seed;
    float px;     // one pixel
    float aspect; // the right edge
    bool light;   // a light theme: the ground is pale

    float hash(int x, int y, int k = 0) const
    {
        std::uint32_t h = seed * 0x9e3779b1u ^ static_cast<std::uint32_t>(x) * 0x85ebca6bu ^
                          static_cast<std::uint32_t>(y) * 0xc2b2ae35u ^ static_cast<std::uint32_t>(k) * 0x27d4eb2fu;
        h = (h ^ h >> 15) * 0x2c1b3c6du;
        h = (h ^ h >> 12) * 0x297a2d39u;
        return static_cast<float>((h ^ h >> 15) >> 8) / 16777216.0f;
    }
    float noise(float x, float y, int k = 0) const
    {
        const float fx = std::floor(x), fy = std::floor(y);
        const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
        const float u = step(0, 1, x - fx), v = step(0, 1, y - fy);
        const float a = hash(ix, iy, k), b = hash(ix + 1, iy, k), c = hash(ix, iy + 1, k), d = hash(ix + 1, iy + 1, k);
        return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
    }
    float fbm(float x, float y, int k = 0, int octaves = 4) const // 0..1, mostly .25 to .75
    {
        float sum = 0.0f, amp = 0.5f, all = 0.0f;
        for (int i = 0; i < octaves; ++i, amp *= 0.5f)
        {
            sum += noise(x, y, k + i * 17) * amp;
            all += amp;
            x = x * 2.03f + 11.3f, y = y * 2.03f + 4.7f;
        }
        return sum / all;
    }
    // A line of the given half width, one pixel soft, at distance d.
    float line(float d, float half) const
    {
        return 1.0f - step(half - px * 0.5f, half + px, std::fabs(d));
    }
    float inside(float d) const // d < 0 is inside
    {
        return 1.0f - step(-px, px, d);
    }
    Ink ramp(float v) const // ground to light through the whole palette
    {
        v = clamp01(v) * (THEME_PAINTS - 1);
        const int i = std::min(static_cast<int>(v), THEME_PAINTS - 2);
        return mix(p[i], p[i + 1], v - static_cast<float>(i));
    }
    Ink pick(float v) const // one of the lively colours
    {
        return p[2 + std::min(static_cast<int>(v * 3.0f), 2)];
    }
};

float segment(float x, float y, float ax, float ay, float bx, float by)
{
    const float dx = bx - ax, dy = by - ay;
    const float t = clamp01(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + 1e-9f));
    return std::hypot(x - ax - dx * t, y - ay - dy * t);
}

// ---- patterns ----

// Overlapping art deco fans with rings and ribs.
Ink fans(const Brush &b, float x, float y)
{
    constexpr float kReach = 0.57f; // of a fan; 0.56 just closes the pattern
    const float n = 3.1f, u = x * n + b.hash(1, 1), v = y * n * 2.0f + b.hash(1, 2);
    for (int row = static_cast<int>(std::floor(v)) + 2; static_cast<float>(row) >= v; --row) // the nearest row first
    {
        const float shift = row & 1 ? 0.5f : 0.0f;
        const float col = std::floor(u - shift + 0.5f);
        const float dx = u - shift - col, dy = (static_cast<float>(row) - v) * 0.5f;
        const float d = std::hypot(dx, dy) / kReach;
        if (dy < 0.0f || d > 1.0f)
            continue;
        const float tone = b.hash(static_cast<int>(col), row, 3), at = d * 5.0f;
        const float angle = std::atan2(dy, dx) / kPi;
        const int ring = static_cast<int>(at);
        const float px = b.px * n / kReach;
        Ink c = mix(b.p[0], b.p[1], 0.25f + 0.75f * tone);
        if (ring == 1 || ring == 3)
            c = mix(c, tone > 0.62f ? b.p[3] : b.p[2], 0.75f);
        if (ring == 2 || ring == 4) // ribs
        {
            const float rib = std::fabs(fract(angle * (ring == 4 ? 15.0f : 9.0f)) - 0.5f);
            c = mix(c, b.p[4], step(0.30f, 0.38f, rib) * (ring == 4 ? 0.55f : 0.35f));
        }
        if (ring == 0)
            c = b.p[4];
        c = mix(c, b.p[4], (1.0f - step(0.0f, 0.07f + px * 5.0f, std::fabs(at - std::round(at)))) * 0.9f);
        c = mix(c, b.p[5], (1.0f - step(0.0f, 0.02f + px, std::fabs(d - 0.975f))) * 0.8f);
        return lit(c, b.light ? 0.95f + 0.05f * d : 0.62f + 0.5f * d);
    }
    return b.p[0]; // not reached: the fans leave no gap
}

// Heavy folded silk.
Ink silk(const Brush &b, float x, float y)
{
    const float sway = b.fbm(x * 1.1f, y * 0.8f, 1), fine = b.fbm(x * 3.0f + sway * 2.0f, y * 0.9f, 2);
    const float phase = (x * 2.6f - y * 0.5f + sway * 2.6f + fine * 0.35f) * 2.0f * kPi;
    const float fold = 0.5f + 0.5f * std::sin(phase + 0.7f * std::sin(phase * 0.5f + y * 2.0f));
    const float small = 0.5f + 0.5f * std::sin(phase * 3.0f + fine * 6.0f);
    const float shine = std::pow(fold, 5.0f);
    Ink c = mix(b.p[0], b.p[1], step(0.0f, 0.45f, fold * 0.8f + small * 0.2f));
    c = mix(c, b.p[2], step(0.3f, 0.85f, fold * 0.8f + small * 0.2f));
    c = mix(c, b.p[3], step(0.55f, 1.0f, fold) * 0.6f);
    c = mix(c, b.p[4], shine * (0.22f + 0.25f * small));
    c = mix(c, b.p[5], std::pow(fold, 22.0f) * 0.38f);
    const float weave = std::sin((x + y) * 420.0f) * std::sin((x - y) * 420.0f);
    return lit(c, 1.0f + weave * 0.025f);
}

// Ink poured in water, with thin bright veins.
Ink marble(const Brush &b, float x, float y)
{
    const float s = 1.5f, qx = b.fbm(x * s, y * s, 1), qy = b.fbm(x * s + 5.2f, y * s + 1.3f, 2);
    const float r = b.fbm(x * s + 3.4f * qx, y * s + 3.4f * qy, 3, 5);
    const float r2 = b.fbm(x * s * 1.4f + 2.6f * r, y * s * 1.4f + 2.0f * qx, 4);
    Ink c = mix(b.p[0], b.p[1], step(0.25f, 0.6f, r));
    c = mix(c, b.p[2], step(0.45f, 0.72f, r) * 0.9f);
    c = mix(c, b.p[3], step(0.52f, 0.75f, r2) * 0.75f);
    const float vein = std::fabs(fract(r * 5.0f + qx) - 0.5f), hair = std::fabs(fract(r2 * 9.0f) - 0.5f);
    c = mix(c, b.p[4], (1.0f - step(0.0f, 0.09f, vein)) * 0.85f);
    c = mix(c, b.p[5], (1.0f - step(0.0f, 0.025f, vein)) * 0.8f);
    return mix(c, b.p[5], (1.0f - step(0.0f, 0.05f, hair)) * 0.22f);
}

// A map's height lines.
Ink contours(const Brush &b, float x, float y)
{
    const auto height = [&](float u, float v) { return b.fbm(u * 1.5f, v * 1.5f, 1, 4) * 17.0f; };
    const float h = height(x, y), e = b.px * 1.5f;
    const float slope = std::hypot(height(x + e, y) - h, height(x, y + e) - h) / e;
    const float level = std::floor(h), d = std::min(h - level, level + 1.0f - h) / std::max(slope, 0.6f);
    const float up = clamp01((h - 4.5f) / 8.5f);
    Ink c = mix(b.p[0], b.p[1], step(0.0f, 0.45f, up));
    c = mix(c, b.p[2], step(0.35f, 0.75f, up));
    c = mix(c, b.p[3], step(0.72f, 1.0f, up) * 0.85f);
    c = lit(c, 0.94f + 0.12f * (h - level));
    const bool bold = static_cast<int>(std::round(h)) % 4 == 0;
    return mix(c, bold ? b.p[4] : mix(b.p[3], b.p[4], 0.5f), b.line(d, bold ? 0.0036f : 0.0016f) * (bold ? 0.95f : 0.6f));
}

// Cut paper waves in front of a striped sun.
Ink waves(const Brush &b, float x, float y)
{
    const float sx = b.aspect * (0.62f + 0.16f * b.hash(1, 1)), sy = 0.36f + 0.08f * b.hash(1, 2), sr = 0.25f;
    const auto edge = [&](int k, float u) {
        const float f = 1.6f + 0.35f * static_cast<float>(k);
        return 0.34f + 0.088f * static_cast<float>(k) + (b.noise(u * f + b.hash(k, 3) * 40.0f, 0.5f, k) - 0.5f) * 0.22f +
               std::sin(u * (3.0f + static_cast<float>(k)) + b.hash(k, 4) * 6.0f) * 0.022f;
    };
    constexpr int kLayers = 8;
    for (int k = kLayers - 1; k >= 0; --k)
    {
        const float d = y - edge(k, x);
        if (d < 0.0f)
            continue;
        const float f = static_cast<float>(k) / (kLayers - 1);
        Ink c = b.light ? mix(b.p[1], k & 1 ? b.p[3] : b.p[4], 0.2f + 0.7f * f)
                        : mix(k & 1 ? b.p[3] : b.p[4], b.p[0], 0.22f + 0.72f * f);
        const float ruled = fract(d * 34.0f);
        if (d < 0.105f)
            c = mix(c, b.p[5], (1.0f - step(0.06f, 0.06f + b.px * 60.0f, std::fabs(ruled - 0.5f))) * (0.40f - d * 3.0f));
        if (k < kLayers - 1) // the layer in front throws a shadow on this one
            c = lit(c, 1.0f - 0.30f * (1.0f - step(0.0f, 0.05f, edge(k + 1, x) - y)));
        return mix(c, b.p[5], (1.0f - step(0.0f, 0.004f + b.px, d)) * 0.55f);
    }
    const float d = std::hypot(x - sx, y - sy);
    Ink c = mix(b.p[0], b.p[2], clamp01(y * 1.9f));
    c = mix(c, b.p[3], std::exp(-std::max(d - sr, 0.0f) * 5.0f) * 0.45f);
    for (int i = 1; i < 5; ++i)
        c = mix(c, b.p[4], b.line(d - sr - 0.055f * static_cast<float>(i), 0.0014f) * (0.6f - 0.12f * static_cast<float>(i)));
    const float slit = 0.035f + 0.10f * clamp01((sy + sr - y) / (2.0f * sr)), row = fract(y * 21.0f);
    const float cut = y > sy - 0.05f ? step(0.0f, 0.1f, row - (0.42f - slit * 3.0f)) : 1.0f;
    return mix(c, mix(b.p[5], b.p[4], clamp01((y - sy + sr) / (2.0f * sr))), b.inside(d - sr) * cut);
}

// Rings of rain meeting on dark water.
Ink ripples(const Brush &b, float x, float y)
{
    float sum = 0.0f, crest = 0.0f, near = 0.0f;
    for (int i = 0; i < 8; ++i)
    {
        const float cx = (static_cast<float>(i) + b.hash(i, 1)) / 8.0f * b.aspect, cy = b.hash(i, 2);
        const float d = std::hypot(x - cx, (y - cy) * 1.5f), reach = 0.18f + 0.34f * b.hash(i, 3);
        const float fade = 1.0f - step(reach * 0.35f, reach, d);
        const float wave = std::sin(d * (75.0f + 45.0f * b.hash(i, 4)));
        sum += wave * fade;
        crest = std::max(crest, step(0.80f, 0.98f, wave) * fade);
        near += std::exp(-d * 11.0f);
    }
    const float drift = b.fbm(x * 1.7f + sum * 0.05f, y * 3.4f, 9);
    Ink c = mix(b.p[0], b.p[2], step(0.28f, 0.75f, drift) * 0.95f);
    c = mix(c, b.p[1], clamp01(-sum) * 0.7f);
    c = mix(c, b.p[3], clamp01(sum) * 0.45f);
    c = mix(c, b.p[4], crest * 0.8f);
    return mix(c, b.p[5], std::min(near * near * 0.5f + crest * near * 0.6f, 0.85f));
}

// City lights out of focus behind a wet window.
Ink lights(const Brush &b, float x, float y)
{
    Ink c = mix(b.p[0], b.p[1], b.fbm(x * 1.4f, y * 1.4f, 1));
    c = mix(c, b.p[2], step(0.55f, 0.8f, b.fbm(x * 0.9f + 3.0f, y * 2.0f, 2)) * 0.6f);
    for (int i = 0; i < 52; ++i)
    {
        const float z = b.hash(i, 5), size = 0.03f + 0.13f * z * z;
        const float cx = b.hash(i, 1) * (b.aspect + 0.1f) - 0.05f, cy = 0.12f + 0.76f * (0.5f * b.hash(i, 2) + 0.5f * b.hash(i, 3));
        if ((x - cx) * (x - cx) + (y - cy) * (y - cy) > size * size * 1.2f)
            continue;
        const float a = std::atan2(y - cy, x - cx), six = std::cos(kPi / 6.0f) / std::cos(std::fmod(a + 7.0f * kPi, kPi / 3.0f) - kPi / 6.0f);
        const float d = std::hypot(x - cx, y - cy) / (size * (0.45f + 0.55f * six)), soft = b.px * 1.5f / size;
        if (d > 1.0f + soft)
            continue;
        const Ink colour = i % 5 == 0 ? b.p[5] : b.pick(b.hash(i, 4));
        const float body = 1.0f - step(1.0f - soft, 1.0f + soft, d), rim = step(0.72f, 0.96f, d) * body;
        c = mix(c, colour, body * (0.30f + 0.34f * b.hash(i, 6)) + rim * 0.28f);
    }
    const float slant = x * 21.0f + y * 3.0f, lane = std::floor(slant), run = y * 1.3f + b.hash(static_cast<int>(lane), 8) * 7.0f;
    const float drop = fract(run), bead = std::hypot((fract(slant) - 0.5f) / 21.0f, (drop - 0.8f) / 1.6f);
    if (b.hash(static_cast<int>(lane), static_cast<int>(std::floor(run)), 9) > 0.55f)
    {
        c = mix(c, b.p[5], b.inside(bead - 0.0085f) * 0.75f);
        c = mix(c, b.p[4], b.line((fract(slant) - 0.5f) / 21.0f, 0.0018f) * step(0.2f, 0.8f, drop) * (drop < 0.8f ? 0.5f : 0.0f));
    }
    return c;
}

// A folded paper landscape of triangles.
Ink facets(const Brush &b, float x, float y)
{
    const float n = 6.0f, u = x * n, v = y * n;
    const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
    const auto corner = [&](int i, int j, float &cx, float &cy) {
        cx = static_cast<float>(i) + (b.hash(i, j, 1) - 0.5f) * 0.82f;
        cy = static_cast<float>(j) + (b.hash(i, j, 2) - 0.5f) * 0.82f;
    };
    for (int j = iy - 1; j <= iy + 1; ++j)
        for (int i = ix - 1; i <= ix + 1; ++i)
        {
            float ax, ay, bx, by, cx, cy, dx, dy;
            corner(i, j, ax, ay), corner(i + 1, j, bx, by), corner(i, j + 1, cx, cy), corner(i + 1, j + 1, dx, dy);
            for (int half = 0; half < 2; ++half)
            {
                const float px = half ? dx : ax, py = half ? dy : ay;
                const float w = (by - cy) * (px - cx) + (cx - bx) * (py - cy);
                if (std::fabs(w) < 1e-6f) // three corners in a line
                    continue;
                const float s = ((by - cy) * (u - cx) + (cx - bx) * (v - cy)) / w;
                const float t = ((cy - py) * (u - cx) + (px - cx) * (v - cy)) / w;
                if (s < 0.0f || t < 0.0f || s + t > 1.0f)
                    continue;
                const float mx = (px + bx + cx) / 3.0f / n, my = (py + by + cy) / 3.0f / n;
                const float rise = b.fbm(mx * 1.3f, my * 1.3f, 4), tone = b.hash(i, j, 5 + half);
                Ink c = b.ramp(0.02f + step(0.24f, 0.78f, rise) * 0.72f + (tone - 0.5f) * 0.26f);
                c = lit(c, 0.93f + 0.14f * s);
                const float rim = std::min({s * std::fabs(w), t * std::fabs(w), (1.0f - s - t) * std::fabs(w)}) / n;
                return mix(c, b.p[5], (1.0f - step(0.0f, 0.003f + b.px, rim)) * (b.light ? 0.85f : 0.30f));
            }
        }
    return b.p[1];
}

// Stained glass.
Ink glass(const Brush &b, float x, float y)
{
    const float n = 5.4f, u = x * n + (b.noise(x * 4.0f, y * 4.0f, 8) - 0.5f) * 0.5f, v = y * n;
    const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
    float d1 = 9.0f, d2 = 9.0f, ox = 0, oy = 0;
    int ci = 0, cj = 0;
    for (int j = iy - 2; j <= iy + 2; ++j)
        for (int i = ix - 2; i <= ix + 2; ++i)
        {
            const float dx = static_cast<float>(i) + 0.1f + 0.8f * b.hash(i, j, 1) - u;
            const float dy = static_cast<float>(j) + 0.1f + 0.8f * b.hash(i, j, 2) - v, d = std::hypot(dx, dy);
            if (d < d1)
                d2 = d1, d1 = d, ci = i, cj = j, ox = dx, oy = dy;
            else if (d < d2)
                d2 = d;
        }
    const float tone = b.hash(ci, cj, 3), edge = (d2 - d1) / n;
    Ink c = mix(b.pick(b.hash(ci, cj, 4)), b.p[1], tone * 0.75f);
    c = lit(c, 0.82f + 0.30f * clamp01(0.5f + (ox + oy) * 0.7f) + 0.10f * (b.fbm(x * 14.0f, y * 14.0f, 6, 2) - 0.5f));
    c = mix(c, b.p[5], (1.0f - step(0.012f, 0.040f, edge)) * 0.30f);
    c = mix(c, b.p[5], step(0.62f, 0.0f, d1) * (tone > 0.72f ? 0.45f : 0.08f));
    return mix(c, b.light ? b.p[5] : lit(b.p[0], 0.55f), 1.0f - step(0.009f, 0.013f + b.px, edge));
}

// A glowing maze of arcs.
Ink maze(const Brush &b, float x, float y)
{
    const float n = 6.5f, u = x * n, v = y * n;
    const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
    float fx = fract(u), fy = fract(v);
    if (b.hash(ix, iy, 1) > 0.5f)
        fx = 1.0f - fx;
    const float d1 = std::fabs(std::hypot(fx, fy) - 0.5f), d2 = std::fabs(std::hypot(1.0f - fx, 1.0f - fy) - 0.5f);
    const float d = std::min(d1, d2) / n, hue = b.fbm(x * 1.3f, y * 1.3f, 2);
    const Ink tube = mix(b.p[3], b.p[4], step(0.42f, 0.58f, hue));
    Ink c = mix(b.p[0], b.p[1], b.fbm(x * 2.0f, y * 2.0f, 5));
    const float grid = std::min(std::fabs(fract(u * 4.0f) - 0.5f), std::fabs(fract(v * 4.0f) - 0.5f));
    c = mix(c, b.p[2], (1.0f - step(0.0f, 0.06f, grid)) * 0.16f);
    c = mix(c, tube, std::exp(-d * 34.0f) * 0.55f);
    c = mix(c, tube, b.line(d - 0.0165f, 0.0035f) * 0.9f);
    c = mix(c, mix(tube, b.p[5], 0.75f), b.line(d, 0.0042f));
    const float node = std::hypot(fract(u + 0.5f) - 0.5f, fract(v + 0.5f) - 0.5f) / n;
    if (b.hash(static_cast<int>(std::floor(u + 0.5f)), static_cast<int>(std::floor(v + 0.5f)), 7) > 0.8f)
        c = mix(c, b.p[5], b.line(node - 0.016f, 0.0025f) * 0.8f), c = mix(c, b.p[4], b.inside(node - 0.007f));
    return c;
}

// An arcade carpet: loose neon shapes over fine dots.
Ink confetti(const Brush &b, float x, float y)
{
    Ink c = mix(b.p[0], b.p[1], step(0.35f, 0.7f, b.fbm(x * 1.5f, y * 1.5f, 1)));
    const float gx = fract(x * 34.0f) - 0.5f, gy = fract(y * 34.0f) - 0.5f;
    c = mix(c, b.p[2], (1.0f - step(0.10f, 0.20f, std::hypot(gx, gy))) * 0.45f);
    const float n = 4.6f, u = x * n + b.hash(3, 3), v = y * n + b.hash(3, 4);
    const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
    for (int j = iy - 1; j <= iy + 1; ++j)
        for (int i = ix - 1; i <= ix + 1; ++i)
        {
            const float dx = u - static_cast<float>(i) - 0.25f - 0.5f * b.hash(i, j, 1);
            const float dy = v - static_cast<float>(j) - 0.25f - 0.5f * b.hash(i, j, 2);
            const float a = b.hash(i, j, 3) * 2.0f * kPi, s = std::sin(a), k = std::cos(a);
            const float px = dx * k + dy * s, py = dy * k - dx * s;
            const float size = 0.26f + 0.16f * b.hash(i, j, 4);
            const int shape = static_cast<int>(b.hash(i, j, 5) * 7.0f);
            float d = 9.0f, fill = 0.0f;
            if (shape == 0) // ring
                d = std::fabs(std::hypot(px, py) - size * 0.8f);
            else if (shape == 1) // triangle
                d = std::fabs(std::max(std::fabs(px) * 0.866f + py * 0.5f, -py) - size * 0.55f);
            else if (shape == 2 || shape == 3) // zigzag or squiggle
            {
                const float along = px / (size * 0.6f), wave = shape == 2 ? std::fabs(fract(along * 0.5f) * 2.0f - 1.0f) - 0.5f : 0.5f * std::sin(along * kPi);
                d = std::max(std::fabs(py - wave * size * 0.65f) * (shape == 2 ? 0.75f : 0.8f), std::fabs(px) - size * 1.35f);
            }
            else if (shape == 4) // half disc
                fill = std::hypot(px, py) < size * 0.75f && py > 0.0f ? 1.0f : 0.0f;
            else if (shape == 5) // cross
                d = std::max(std::min(std::fabs(px), std::fabs(py)), std::max(std::fabs(px), std::fabs(py)) - size * 0.7f);
            else // striped square
                fill = std::max(std::fabs(px), std::fabs(py)) < size * 0.62f && fract(px * 9.0f) < 0.5f ? 1.0f : 0.0f;
            const Ink colour = b.pick(b.hash(i, j, 6));
            d /= n;
            c = mix(c, colour, std::exp(-std::max(d, 0.0f) * 45.0f) * 0.35f);
            c = mix(c, colour, std::max(b.line(d, 0.0085f), fill * 0.92f));
            c = mix(c, b.p[5], b.line(d, 0.0022f) * 0.75f);
        }
    return c;
}

// Layers of rock, broken by a fault.
Ink strata(const Brush &b, float x, float y)
{
    const float fault = (x - b.aspect * (0.3f + 0.4f * b.hash(1, 1))) + (y - 0.5f) * (0.5f - b.hash(1, 2));
    const float bend = (b.fbm(x * 1.1f, y * 0.35f, 1) - 0.5f) * 0.75f + (b.hash(1, 3) - 0.5f) * 0.3f * x;
    float v = (y + bend + (fault > 0.0f ? 0.085f : 0.0f)) * 10.0f;
    v += (b.noise(v * 0.9f, 3.0f, 2) - 0.5f) * 1.6f;
    const int id = static_cast<int>(std::floor(v));
    const float f = fract(v), pick = b.hash(id, 7), grain = b.fbm(x * 26.0f, v * 7.0f, 4, 2);
    Ink c = pick < 0.30f ? b.p[1] : pick < 0.52f ? b.p[2] : pick < 0.72f ? b.p[3] : pick < 0.90f ? mix(b.p[2], b.p[4], 0.7f) : b.p[0];
    if (b.hash(id, 8) > 0.55f) // finely banded
        c = mix(c, b.p[0], step(0.52f, 0.62f, fract(f * (3.0f + std::floor(4.0f * b.hash(id, 9))) + grain * 0.3f)) * 0.40f);
    if (b.hash(id, 10) > 0.80f) // pebbles
        c = mix(c, b.p[5], step(0.72f, 0.80f, b.noise(x * 30.0f, v * 5.0f, 5)) * 0.55f);
    c = lit(c, (b.light ? 0.92f : 0.70f) + 0.26f * f + 0.22f * (grain - 0.5f));
    c = mix(c, b.p[5], (1.0f - step(0.0f, 0.05f, f)) * 0.42f);
    return mix(c, lit(b.p[0], b.light ? 0.7f : 0.4f), (1.0f - step(0.0f, 0.006f + b.px, std::fabs(fault))) * 0.55f);
}

// Layered flowers.
Ink petals(const Brush &b, float x, float y)
{
    const float ground = b.fbm(x * 2.0f, y * 2.0f, 1);
    Ink c = mix(b.p[0], b.p[1], ground);
    c = mix(c, b.p[2], (1.0f - step(0.0f, 0.10f, std::fabs(fract(ground * 9.0f) - 0.5f))) * 0.35f);
    const float n = 2.9f, u = x * n + b.hash(2, 1), v = y * n + b.hash(2, 2);
    const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
    float top = -1.0f;
    for (int j = iy - 1; j <= iy + 1; ++j)
        for (int i = ix - 1; i <= ix + 1; ++i)
        {
            const float order = b.hash(i, j, 9);
            const float dx = u - static_cast<float>(i) - 0.15f - 0.7f * b.hash(i, j, 1), dy = v - static_cast<float>(j) - 0.15f - 0.7f * b.hash(i, j, 2);
            const float size = 0.42f + 0.30f * b.hash(i, j, 3), r = std::hypot(dx, dy) / size;
            if (order < top || r > 1.0f)
                continue;
            const float count = 5.0f + std::floor(b.hash(i, j, 4) * 5.0f), a = std::atan2(dy, dx) + b.hash(i, j, 5) * 6.0f;
            const Ink outer = b.hash(i, j, 6) > 0.5f ? b.p[4] : b.p[3], inner = b.hash(i, j, 7) > 0.4f ? b.p[5] : b.p[4];
            for (int ring = 3; ring >= 0; --ring) // from the heart outwards: the first that holds the point is in front
            {
                const float reach = 1.0f - 0.22f * static_cast<float>(ring), leaf = (a + static_cast<float>(ring) * kPi / count) * count / (2.0f * kPi);
                const float across = std::fabs(fract(leaf) - 0.5f) * 2.0f, shape = reach * (0.62f + 0.38f * std::sqrt(std::max(0.0f, 1.0f - across * across)));
                if (r > shape || across > 0.97f)
                    continue;
                const float out = r / shape;
                Ink p = mix(mix(b.p[1], outer, 0.35f + 0.65f * out), inner, static_cast<float>(ring) * 0.17f);
                p = lit(p, (b.light ? 0.86f : 0.66f) + 0.34f * out - 0.12f * across);
                p = mix(p, b.p[5], (1.0f - step(0.02f, 0.05f, std::fabs(across - 0.0f))) * 0.28f * out);
                p = mix(p, b.p[5], step(0.93f, 0.99f, out) * 0.45f);
                c = p, top = order;
                break;
            }
            if (r < 0.15f)
                c = mix(b.p[4], b.p[5], step(0.5f, 0.6f, fract(r * 22.0f + a))), top = order;
        }
    return c;
}

// Northern lights over ridges.
Ink aurora(const Brush &b, float x, float y)
{
    Ink c = mix(b.p[0], b.p[1], step(0.0f, 1.0f, y));
    const int sx = static_cast<int>(std::floor(x * 46.0f)), sy = static_cast<int>(std::floor(y * 46.0f));
    if (const float s = b.hash(sx, sy, 1); s > 0.90f)
    {
        const float d = std::hypot(fract(x * 46.0f) - 0.2f - 0.6f * b.hash(sx, sy, 2), fract(y * 46.0f) - 0.2f - 0.6f * b.hash(sx, sy, 3)) / 46.0f;
        c = mix(c, b.p[5], b.inside(d - 0.0012f - 0.0022f * (s - 0.9f) * 10.0f) * 0.9f);
    }
    for (int k = 0; k < 4; ++k)
    {
        const float z = static_cast<float>(k), foot = 0.40f + 0.11f * z + (b.fbm(x * (1.0f + 0.3f * z), z * 3.0f, 10 + k, 3) - 0.5f) * 0.75f;
        const float up = foot - y, bent = x + b.noise(y * 2.0f, z, 20 + k) * 0.12f;
        const float rays = 0.45f + 0.55f * b.noise(bent * 34.0f, z, 30 + k) * (0.6f + 0.8f * b.noise(bent * 7.0f, z, 40 + k));
        const float glow = up > 0.0f ? std::exp(-up * (4.2f - 0.6f * z)) : std::exp(up * 55.0f);
        c = mix(c, mix(k & 1 ? b.p[3] : b.p[4], b.p[3], clamp01(up * 2.2f)), clamp01(glow * rays * 0.95f));
        c = mix(c, b.p[5], (1.0f - step(0.0f, 0.018f, std::fabs(up - 0.006f))) * rays * 0.5f);
    }
    for (int k = 0; k < 3; ++k)
    {
        const float z = static_cast<float>(k), at = x * (2.6f + z) + b.hash(k, 50) * 30.0f, cell = std::floor(at);
        const float left = b.hash(static_cast<int>(cell), k, 51), right = b.hash(static_cast<int>(cell) + 1, k, 51);
        const float top = 0.70f + 0.10f * z - 0.17f * (left + (right - left) * (at - cell)) - 0.02f * b.fbm(x * 12.0f, z, 60);
        c = mix(c, lit(mix(b.p[0], right > left ? b.p[2] : b.p[1], 0.55f - 0.20f * z), 0.9f - 0.2f * z), b.inside(top - y));
    }
    return c;
}

// Pixel creatures on a dithered screen.
Ink sprites(const Brush &b, float x, float y)
{
    const float n = 72.0f;
    const int ix = static_cast<int>(std::floor(x * n)), iy = static_cast<int>(std::floor(y * n));
    static constexpr int kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const float dither = (static_cast<float>(kBayer[iy & 3][ix & 3]) + 0.5f) / 16.0f;
    const float field = b.fbm(static_cast<float>(ix) / n * 1.6f, static_cast<float>(iy) / n * 1.6f, 1);
    const int tone = static_cast<int>(clamp01((field - 0.22f) * 1.7f) * 2.6f + dither);
    Ink c = b.p[std::min(tone, 2)];
    constexpr int kCell = 14, kSize = 9;
    const int cx = ix / kCell, cy = iy / kCell;
    const int jx = static_cast<int>(b.hash(cx, cy, 2) * 5.0f), jy = static_cast<int>(b.hash(cx, cy, 3) * 5.0f);
    int sx = ix - cx * kCell - jx;
    const int sy = iy - cy * kCell - jy;
    if (b.hash(cx, cy, 4) > 0.22f && sx >= 0 && sx < kSize && sy >= 0 && sy < kSize)
    {
        const int kind = static_cast<int>(b.hash(cx, cy, 5) * 1000.0f);
        const auto on = [&](int u, int v) {
            u = std::min(u, kSize - 1 - u); // mirrored
            if (u < 0 || v < 0 || v >= kSize)
                return false;
            const float middle = 1.0f - 0.11f * static_cast<float>(std::abs(v - 4)) - 0.10f * static_cast<float>(4 - u);
            return b.hash(kind + u, v, 6) < middle * 0.92f;
        };
        if (on(sx, sy))
        {
            c = b.pick(b.hash(cx, cy, 7) * 0.66f + 0.34f);
            if (sy > 0 && !on(sx, sy - 1))
                c = mix(c, b.p[5], 0.7f);
            else if (!on(sx, sy + 1))
                c = lit(c, 0.68f);
            if (sy == 3 && (sx == 3 || sx == 5))
                c = b.light ? b.p[5] : lit(b.p[0], 0.5f);
        }
        else if (on(sx - 1, sy - 1))
            c = lit(b.p[0], b.light ? 0.8f : 0.4f);
    }
    const float gx = fract(x * n), gy = fract(y * n); // the gaps between the dots of the screen
    return lit(c, std::min(gx, gy) < 0.14f ? 0.90f : 1.0f);
}

// Overlapping leaves with veins.
Ink leaves(const Brush &b, float x, float y)
{
    Ink c = lit(b.p[0], b.light ? 1.0f : 0.8f);
    float shade = 0.0f;
    for (int layer = 0; layer < 4; ++layer)
    {
        const float z = static_cast<float>(layer), n = 3.4f - 0.35f * z, u = x * n + 7.0f * z + b.hash(layer, 1), v = y * n + 3.0f * z;
        const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
        float order = -1.0f;
        for (int j = iy - 1; j <= iy + 1; ++j)
            for (int i = ix - 1; i <= ix + 1; ++i)
            {
                if (b.hash(i, j, layer * 9 + 2) > 0.74f || b.hash(i, j, layer * 9 + 3) < order)
                    continue;
                const float dx = u - static_cast<float>(i) - 0.5f - 0.5f * (b.hash(i, j, layer * 9 + 4) - 0.5f), dy = v - static_cast<float>(j) - 0.5f - 0.5f * (b.hash(i, j, layer * 9 + 5) - 0.5f);
                const float a = b.hash(i, j, layer * 9 + 6) * 2.0f * kPi, along = dx * std::cos(a) + dy * std::sin(a);
                const float t = along / 1.45f + 0.5f; // stalk to tip
                if (t < 0.0f || t > 1.0f)
                    continue;
                const float curve = 0.10f * std::sin(t * kPi) * (b.hash(i, j, layer * 9 + 7) > 0.5f ? 1.0f : -1.0f);
                const float side = dy * std::cos(a) - dx * std::sin(a) - curve, half = 0.31f * std::sin(std::pow(t, 0.8f) * kPi) * (1.0f - 0.25f * t);
                const float in = half - std::fabs(side);
                if (in < 0.0f)
                {
                    if (in > -0.07f)
                        shade = std::max(shade, (0.07f + in) / 0.07f);
                    continue;
                }
                order = b.hash(i, j, layer * 9 + 3);
                const float depth = 0.30f + 0.22f * z, vein = fract(t * 8.0f - std::fabs(side) * 5.5f);
                Ink leaf = mix(b.p[1], b.hash(i, j, layer * 9 + 8) > 0.66f ? b.p[4] : b.hash(i, j, layer * 9 + 8) > 0.33f ? b.p[3] : b.p[2], depth);
                leaf = lit(leaf, (side > 0.0f ? 1.08f : 0.84f) * (0.80f + 0.25f * t));
                leaf = mix(leaf, b.p[5], (1.0f - step(0.0f, 0.10f, std::fabs(vein - 0.5f))) * 0.20f);
                leaf = mix(leaf, b.p[5], b.line(side / n, 0.0026f) * 0.55f);
                c = mix(leaf, b.p[5], (1.0f - step(0.0f, 0.016f, in)) * 0.30f);
                shade = 0.0f;
            }
        if (layer < 3 && shade > 0.0f)
            c = lit(c, 1.0f - 0.22f * shade), shade = 0.0f;
    }
    return c;
}

// Sparks and heat drawn along a slow stream.
Ink flow(const Brush &b, float x, float y)
{
    const float wx = b.fbm(x * 1.2f, y * 1.2f, 1), wy = b.fbm(x * 1.2f + 8.0f, y * 1.2f, 2);
    const float u = x * 0.8f + wx * 1.6f, v = y * 1.1f - x * 0.35f + wy * 1.9f;
    const float wide = b.noise(u * 1.2f, v * 9.0f, 3), fine = b.noise(u * 2.0f, v * 42.0f, 4), hair = b.noise(u * 3.0f, v * 120.0f, 5);
    const float heat = clamp01(b.fbm(x * 1.0f, y * 1.3f, 6) * 1.5f - 0.45f + 0.25f * y);
    float lum = wide * 0.45f + fine * 0.35f + hair * 0.20f;
    lum = step(0.28f, 0.82f, lum) * (0.35f + 0.9f * heat);
    Ink c = mix(b.p[0], b.p[1], step(0.0f, 0.5f, lum));
    c = mix(c, b.p[2], step(0.18f, 0.50f, lum));
    c = mix(c, mix(b.p[3], b.p[4], wide), step(0.36f, 0.75f, lum) * 0.95f);
    c = mix(c, b.p[5], step(0.72f, 1.05f, lum) * 0.7f);
    for (int k = 0; k < 2; ++k)
    {
        const float n = k ? 17.0f : 9.0f, gx = x * n, gy = y * n;
        const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));
        if (b.hash(ix, iy, 7 + k) < 0.70f)
            continue;
        const float d = std::hypot(fract(gx) - 0.3f - 0.4f * b.hash(ix, iy, 9), fract(gy) - 0.3f - 0.4f * b.hash(ix, iy, 10)) / n;
        const float size = 0.0025f + 0.0045f * b.hash(ix, iy, 11);
        c = mix(c, b.p[4], std::exp(-d * 75.0f) * 0.5f * step(0.3f / n, 0.1f / n, d));
        c = mix(c, b.p[5], b.inside(d - size));
    }
    return c;
}

// Herringbone: bricks, tiles or planks.
Ink weave(const Brush &b, float x, float y)
{
    const float n = 6.2f, u = (x + y) * 0.7071f * n + 40.0f, v = (y - x) * 0.7071f * n + 40.0f;
    const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
    // Blocks of 1 x 3, lying and standing by turns.
    const int s = ((ix - iy) % 6 + 6) % 6;
    const bool lying = s < 3;
    const int bx = lying ? ix - s : ix, by = lying ? iy : iy - (5 - s);
    const float across = lying ? v - static_cast<float>(by) : u - static_cast<float>(bx);
    const float along = lying ? u - static_cast<float>(bx) : v - static_cast<float>(by);
    const float tone = b.hash(bx, by, 1), rim = std::min({across, 1.0f - across, along, 3.0f - along}) / n;
    const float grain = b.fbm(along * 1.3f + tone * 50.0f, across * 9.0f + tone * 30.0f, 2, 3);
    Ink c = tone < 0.40f ? b.p[1] : tone < 0.66f ? b.p[2] : tone < 0.86f ? b.p[3] : b.p[4];
    c = mix(c, b.p[1], 0.30f);
    c = lit(c, (lying ? 1.02f : 0.84f) + 0.42f * (grain - 0.5f));
    c = mix(c, b.p[0], (1.0f - step(0.0f, 0.07f, std::fabs(fract(grain * 5.0f) - 0.5f))) * 0.28f);
    c = mix(c, b.p[5], (1.0f - step(0.007f, 0.013f, rim)) * (across < 0.5f ? 0.42f : 0.0f));
    return mix(c, lit(b.p[0], b.light ? 0.82f : 0.45f), 1.0f - step(0.005f, 0.007f + b.px, rim));
}

// A star chart.
Ink atlas(const Brush &b, float x, float y)
{
    const float cloud = b.fbm(x * 1.5f + b.fbm(x * 2.0f, y * 2.0f, 2) * 1.2f, y * 1.9f, 1, 5);
    Ink c = mix(b.p[0], b.p[1], step(0.3f, 0.65f, cloud));
    c = mix(c, b.p[2], step(0.50f, 0.80f, cloud) * 0.9f);
    c = mix(c, b.p[3], step(0.62f, 0.90f, cloud) * 0.5f);
    const float ox = b.aspect * (0.55f + 0.3f * b.hash(1, 1)), oy = 0.35f + 0.3f * b.hash(1, 2), far = std::hypot(x - ox, y - oy);
    const float turn = std::atan2(y - oy, x - ox) / (2.0f * kPi);
    for (int i = 1; i < 6; ++i)
    {
        const float r = 0.17f * static_cast<float>(i) + 0.03f * b.hash(i, 3);
        const float dash = i % 2 ? 1.0f : step(0.4f, 0.5f, fract(turn * 60.0f * static_cast<float>(i)));
        c = mix(c, b.p[4], b.line(far - r, 0.0013f) * 0.55f * dash);
        if (i == 3) // a ruled edge
            c = mix(c, b.p[4], (far > r && far < r + 0.022f && fract(turn * 180.0f) < 0.16f ? 0.6f : 0.0f));
        const float a = b.hash(i, 4) * 2.0f * kPi, d = std::hypot(x - ox - std::cos(a) * r, y - oy - std::sin(a) * r), size = 0.012f + 0.022f * b.hash(i, 5);
        c = mix(c, mix(i & 1 ? b.p[3] : b.p[4], b.p[5], clamp01(0.5f - (y - oy - std::sin(a) * r) / size * 0.5f) * 0.6f), b.inside(d - size));
    }
    c = mix(c, b.p[4], std::exp(-far * 14.0f) * 0.55f);
    c = mix(c, b.p[5], b.inside(far - 0.028f));
    const float n = 6.0f, u = x * n, v = y * n;
    const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
    const auto star = [&](int i, int j, float &sx, float &sy) { sx = static_cast<float>(i) + 0.1f + 0.8f * b.hash(i, j, 6), sy = static_cast<float>(j) + 0.1f + 0.8f * b.hash(i, j, 7); };
    for (int j = iy - 1; j <= iy + 1; ++j)
        for (int i = ix - 1; i <= ix + 1; ++i)
        {
            float ax, ay, bx, by;
            star(i, j, ax, ay);
            const float link = b.hash(i, j, 8);
            star(link > 0.5f ? i + 1 : i, link > 0.5f ? j : j + 1, bx, by);
            if (link < 0.32f || link > 0.72f)
                c = mix(c, b.p[5], b.line(segment(u, v, ax, ay, bx, by) / n, 0.0009f) * 0.42f);
            const float d = std::hypot(u - ax, v - ay) / n, size = 0.0025f + 0.0065f * b.hash(i, j, 9) * b.hash(i, j, 9);
            const float spike = std::max(std::exp(-std::fabs(u - ax) * 60.0f / n * 6.0f), std::exp(-std::fabs(v - ay) * 60.0f / n * 6.0f));
            c = mix(c, b.p[5], std::max(b.inside(d - size), spike * std::exp(-d * 60.0f) * 0.8f));
        }
    return c;
}

// Printed dots over flowing bands.
Ink halftone(const Brush &b, float x, float y)
{
    const auto field = [&](float u, float v) {
        const float w = b.fbm(u * 1.2f, v * 1.2f, 1);
        return 0.5f + 0.5f * std::sin((u * 0.9f + v * 1.3f + w * 2.6f) * 2.0f * kPi);
    };
    const float here = field(x, y);
    Ink c = mix(b.p[0], b.p[1], step(0.2f, 0.9f, here));
    for (int k = 0; k < 2; ++k)
    {
        const float n = 30.0f, a = k ? 0.26f : 0.80f, s = std::sin(a), t = std::cos(a);
        const float u = (x * t + y * s) * n, v = (y * t - x * s) * n, cu = std::floor(u) + 0.5f, cv = std::floor(v) + 0.5f;
        const float gx = (cu * t - cv * s) / n, gy = (cv * t + cu * s) / n;
        const float value = k ? field(gx, gy) : 1.0f - field(gx + 0.22f, gy + 0.1f);
        const float size = 0.62f * step(0.25f, 1.0f, value), d = (std::hypot(u - cu, v - cv) - size) / n;
        c = mix(c, k ? mix(b.p[4], b.p[5], step(0.75f, 1.0f, value) * 0.45f) : mix(b.p[2], b.p[3], 0.6f), size > 0.03f ? b.inside(d) * 0.92f : 0.0f);
    }
    return c;
}

using Pattern = Ink (*)(const Brush &, float, float);
// In the order of themes.py ARTS; "paintings" has no pattern (assets/art).
constexpr Pattern kPatterns[] = {nullptr, fans,   silk,     marble, contours, waves,   ripples, lights, facets, glass, maze,
                                 confetti, strata, petals, aurora, sprites,  leaves,  flow,    weave,  atlas,  halftone};
static_assert(sizeof kPatterns / sizeof *kPatterns == THEME_ARTS);

} // namespace

std::vector<std::uint8_t> paint(const theme_data &theme, std::uint32_t seed, int w, int h, bool face)
{
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    const Pattern pattern = kPatterns[theme.art[seed % 2]];
    if (!pattern)
        return {};
    const float zoom = face ? 0.62f : 1.0f; // a face is small on the screen: fewer, larger shapes
    Brush brush{{}, seed * 7919u + theme.role[THEME_ACCENT], // no two themes share a layout
                zoom / static_cast<float>(h), static_cast<float>(w) / static_cast<float>(h) * zoom,
                theme.light != 0 && !face};
    for (int i = 0; i < THEME_PAINTS; ++i)
    {
        const std::uint32_t c = (face ? theme.face : theme.paint)[i];
        brush.p[i] = {static_cast<float>(c >> 16 & 255) / 255.0f, static_cast<float>(c >> 8 & 255) / 255.0f,
                      static_cast<float>(c & 255) / 255.0f};
    }
    const auto byte = [](float v) { return static_cast<std::uint8_t>(clamp01(v) * 255.0f + 0.5f); };
    std::uint8_t *at = out.data();
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x, at += 4)
        {
            Ink c = pattern(brush, (static_cast<float>(x) + 0.5f) * brush.px, (static_cast<float>(y) + 0.5f) * brush.px);
            // Calmer where the writing goes: the middle of a face, the left of a scene.
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(w), v = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
            c = mix(c, brush.p[1], face ? 0.62f * (1.0f - step(0.16f, 0.46f, std::hypot(u - 0.5f, v - 0.5f)))
                                        : 0.50f * (1.0f - step(0.10f, 0.75f, u)));
            // The words of a room card reach past the middle: no bright sun behind them in a dark theme.
            if (const float bright = 0.3f * c.r + 0.59f * c.g + 0.11f * c.b; !face && !theme.light && bright > 0.30f)
            {
                const float k = (0.30f + (bright - 0.30f) * 0.45f) / bright;
                c = mix(c, {c.r * k, c.g * k, c.b * k}, 1.0f - step(0.62f, 0.80f, u));
            }
            // A white initial stands on every face: bright colours under it are pressed towards a middle grey.
            if (const float bright = 0.3f * c.r + 0.59f * c.g + 0.11f * c.b; face && bright > 0.30f)
            {
                const float k = (0.30f + (bright - 0.30f) * 0.32f) / bright;
                c = {c.r * k, c.g * k, c.b * k};
            }
            at[0] = byte(c.r), at[1] = byte(c.g), at[2] = byte(c.b), at[3] = 255;
        }
    return out;
}

} // namespace hui::app
