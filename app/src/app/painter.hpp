// ps5-discord - Draws the themes' stock pictures: patterns in the theme's own colours.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <vector>

#include "../../../src/themes.h"

namespace hui::app
{

// One picture, RGBA, top row first. The same theme, seed and size give the same picture.
// A face is a square behind a white initial: larger shapes and deeper colours.
std::vector<std::uint8_t> paint(const theme_data &theme, std::uint32_t seed, int w, int h, bool face);

} // namespace hui::app
