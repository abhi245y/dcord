// SPDX-License-Identifier: AGPL-3.0-or-later
// The stock pictures: the same every time, never plain, and a white initial can be read on a face.
#include "app/painter.hpp"

#include <cmath>
#include <cstdio>

static double luminance(const std::uint8_t *p)
{
    const auto f = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(p[0] / 255.0) + 0.7152 * f(p[1] / 255.0) + 0.0722 * f(p[2] / 255.0);
}

int main()
{
    int bad = 0;
    for (int id = 1; id < THEME_COUNT; ++id)
        for (std::uint32_t seed = 0; seed < 20; ++seed) // as Stock counts them: 8 scenes, 12 faces
        {
            const theme_data &t = *theme_by_id(id);
            const bool face = seed >= 8;
            const int w = face ? 64 : 160, h = face ? 64 : 90;
            const auto a = hui::app::paint(t, seed, w, h, face);
            if (a.size() != static_cast<std::size_t>(w * h * 4) || a != hui::app::paint(t, seed, w, h, face))
            {
                std::printf("%s %u: not the same twice\n", t.name, seed), ++bad;
                continue;
            }
            double sum = 0, squares = 0, middle = 0;
            int in_middle = 0;
            for (int i = 0; i < w * h; ++i)
            {
                const double v = (a[i * 4] + a[i * 4 + 1] + a[i * 4 + 2]) / 3.0;
                sum += v, squares += v * v;
                if (std::abs(i % w - w / 2) < w / 5 && std::abs(i / w - h / 2) < h / 5)
                    middle += luminance(&a[i * 4]), ++in_middle;
            }
            const double mean = sum / (w * h), spread = std::sqrt(squares / (w * h) - mean * mean);
            if (spread < 3.0)
                std::printf("%s %u: nearly plain (%.1f)\n", t.name, seed, spread), ++bad;
            const double letter = 1.05 / (middle / in_middle + 0.05);
            if (face && letter < 4.0)
                std::printf("%s %u: a white letter has %.1f:1, needs 4\n", t.name, seed, letter), ++bad;
        }
    if (!hui::app::paint(*theme_by_id(0), 0, 16, 9, false).empty())
        std::puts("the default theme has paintings of its own"), ++bad;
    std::printf("painter: %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
