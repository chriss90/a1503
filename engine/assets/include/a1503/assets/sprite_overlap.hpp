// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "a1503/assets/gfx_file.hpp"

#include <array>
#include <optional>
#include <utility>

namespace a1503::assets {

struct OverlapSprite {
    RgbaImage colour;
    std::optional<RgbaImage> depth;
    int hot_x = 0;
    int hot_y = 0;
};

struct SpriteOverlapStats {
    std::size_t only_a = 0;
    std::size_t only_b = 0;
    std::size_t neither = 0;
    std::size_t a_lower = 0;
    std::size_t b_lower = 0;
    std::size_t tied = 0;
    std::size_t missing_depth = 0;
    std::size_t partially_transparent = 0;
    std::array<std::size_t, 511> raw_depth_delta{};  // B minus A in -255..255
    std::size_t low_changes = 0;
    std::size_t high_changes = 0;
};

struct SpriteOverlapOptions {
    int dx = 0, dy = 0;
    int bias = 0;
    bool render = false;
    bool signed_depth = false;
    std::optional<std::pair<int, int>> pixel{};  // sample relative to A's hot point
};

struct OverlapPixel {
    Rgba colour;
    std::optional<int> raw_depth;
    std::optional<std::int64_t> compared_depth;
};

struct SpriteOverlap {
    SpriteOverlapStats stats;
    int left = 0, top = 0;      // panel origin relative to A's hot point
    int width = 0, height = 0;  // dimensions of a single panel
    std::optional<std::array<OverlapPixel, 2>> probe;
    RgbaImage sheet;            // painter, low first, high first and comparison mask
};

// A is anchored at (0,0), B at (dx,dy). Add bias to B's depth before comparing.
// For a tie or missing depth, B stays in front as in the painter baseline.
SpriteOverlap compare_sprite_depth(const OverlapSprite& a, const OverlapSprite& b, const SpriteOverlapOptions& options);

}  // namespace a1503::assets
