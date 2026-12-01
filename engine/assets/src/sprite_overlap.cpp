// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/sprite_overlap.hpp"

#include <algorithm>
#include <limits>

namespace a1503::assets {
namespace {

void check_image(const RgbaImage& image) {
    if (image.width <= 0 || image.height <= 0 ||
        image.pixels.size() != static_cast<std::uint64_t>(image.width) * static_cast<std::uint64_t>(image.height)) {
        throw FormatError("invalid sprite image dimensions");
    }
}

struct Sample {
    Rgba colour;
    std::optional<int> depth;
};

Sample sample(const OverlapSprite& sprite, std::int64_t x, std::int64_t y) {
    if (x < 0 || y < 0 || x >= sprite.colour.width || y >= sprite.colour.height) return {};
    const auto offset = static_cast<std::size_t>(y) * static_cast<std::size_t>(sprite.colour.width) + static_cast<std::size_t>(x);
    Sample pixel{sprite.colour.pixels[offset], {}};
    if (sprite.depth && sprite.depth->pixels[offset].a > 0) pixel.depth = sprite.depth->pixels[offset].r;
    return pixel;
}

Rgba over(Rgba front, Rgba back) {
    if (front.a == 0) return back.a ? back : Rgba{};
    if (front.a == 255 || back.a == 0) return front;
    const unsigned f = front.a * 255u;
    const unsigned b = back.a * (255u - front.a);
    const unsigned total = f + b;
    const auto channel = [&](unsigned a, unsigned behind) {
        return static_cast<std::uint8_t>((a * f + behind * b + total / 2) / total);
    };
    return {channel(front.r, back.r), channel(front.g, back.g), channel(front.b, back.b),
            static_cast<std::uint8_t>((total + 127) / 255)};
}

}  // namespace

SpriteOverlap compare_sprite_depth(const OverlapSprite& a, const OverlapSprite& b, const SpriteOverlapOptions& options) {
    for (const auto* sprite : {&a, &b}) {
        check_image(sprite->colour);
        if (!sprite->depth) continue;
        check_image(*sprite->depth);
        if (sprite->depth->width != sprite->colour.width || sprite->depth->height != sprite->colour.height) {
            throw FormatError("depth and colour dimensions differ");
        }
    }
    const auto ax = -static_cast<std::int64_t>(a.hot_x), ay = -static_cast<std::int64_t>(a.hot_y);
    const auto bx = static_cast<std::int64_t>(options.dx) - b.hot_x, by = static_cast<std::int64_t>(options.dy) - b.hot_y;
    const auto left = std::min(ax, bx), top = std::min(ay, by);
    const auto width = std::max(ax + a.colour.width, bx + b.colour.width) - left;
    const auto height = std::max(ay + a.colour.height, by + b.colour.height) - top;
    constexpr int max_pixels = 16 * 1024 * 1024;
    if (left < std::numeric_limits<int>::min() || top < std::numeric_limits<int>::min() ||
        left > std::numeric_limits<int>::max() || top > std::numeric_limits<int>::max() ||
        width > max_pixels || height > max_pixels / width) {
        throw FormatError("overlap canvas is too large; move the hot points closer");
    }

    SpriteOverlap out;
    out.left = static_cast<int>(left);
    out.top = static_cast<int>(top);
    out.width = static_cast<int>(width);
    out.height = static_cast<int>(height);
    const auto value = [&](int raw, int bias) {
        const auto depth = options.signed_depth && raw >= 128 ? raw - 256 : raw;
        return static_cast<std::int64_t>(depth) + bias;
    };
    if (options.pixel) {
        const auto [x, y] = *options.pixel;
        const auto probe = [&](const OverlapSprite& sprite, std::int64_t ox, std::int64_t oy, int bias) {
            const auto pixel = sample(sprite, x - ox, y - oy);
            OverlapPixel result{pixel.colour, pixel.depth, {}};
            if (pixel.colour.a > 0 && pixel.depth) result.compared_depth = value(*pixel.depth, bias);
            return result;
        };
        out.probe = std::array{probe(a, ax, ay, 0), probe(b, bx, by, options.bias)};
    }
    if (options.render) {
        out.sheet.width = out.width * 2 + 1;
        out.sheet.height = out.height * 2 + 1;
        out.sheet.pixels.resize(static_cast<std::size_t>(out.sheet.width) * static_cast<std::size_t>(out.sheet.height),
                                Rgba{44, 44, 44, 255});
    }
    const auto put = [&](int x, int y, Rgba pixel) {
        out.sheet.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.sheet.width) + static_cast<std::size_t>(x)] = pixel;
    };

    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            const auto one = sample(a, left + x - ax, top + y - ay);
            const auto two = sample(b, left + x - bx, top + y - by);
            auto& stats = out.stats;
            bool a_lower = false, b_lower = false;
            if (one.colour.a > 0 && two.colour.a > 0 && (one.colour.a != 255 || two.colour.a != 255)) {
                ++stats.partially_transparent;
            }
            Rgba mark{};
            if (!one.colour.a && !two.colour.a) ++stats.neither;
            else if (!two.colour.a) {
                ++stats.only_a;
                mark = {88, 174, 106, 255};
            } else if (!one.colour.a) {
                ++stats.only_b;
                mark = {164, 120, 209, 255};
            } else if (!one.depth || !two.depth) {
                ++stats.missing_depth;
                mark = {160, 160, 160, 255};
            } else {
                ++stats.raw_depth_delta[static_cast<std::size_t>(*two.depth - *one.depth + 255)];
                const auto adjusted_a = value(*one.depth, 0);
                const auto adjusted_b = value(*two.depth, options.bias);
                a_lower = adjusted_a < adjusted_b;
                b_lower = adjusted_b < adjusted_a;
                if (a_lower) {
                    ++stats.a_lower;
                    mark = {246, 100, 79, 255};
                } else if (b_lower) {
                    ++stats.b_lower;
                    mark = {94, 195, 247, 255};
                } else {
                    ++stats.tied;
                    mark = {241, 202, 97, 255};
                }
            }

            const auto baseline = over(two.colour, one.colour);
            const auto swapped = a_lower || b_lower ? over(one.colour, two.colour) : baseline;
            const auto low = a_lower ? swapped : baseline;
            const auto high = b_lower ? swapped : baseline;
            stats.low_changes += low != baseline;
            stats.high_changes += high != baseline;
            if (options.render) {
                put(x, y, baseline);
                put(x + out.width + 1, y, low);
                put(x, y + out.height + 1, high);
                put(x + out.width + 1, y + out.height + 1, mark);
            }
        }
    }
    return out;
}

}  // namespace a1503::assets
