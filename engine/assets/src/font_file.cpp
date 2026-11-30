// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/font_file.hpp"

#include <algorithm>
#include <string>

namespace a1503::assets {

namespace {

// The rows of one glyph's data, as long as their pixels reach.
std::vector<std::vector<std::uint8_t>> decode_rows(Bytes data) {
    std::vector<std::vector<std::uint8_t>> rows(1);
    std::size_t at = 0;
    while (at < data.size()) {
        const std::uint8_t skip = data[at++];
        if (skip == 0xFF) break;
        if (skip == 0xFE) {
            rows.emplace_back();
            continue;
        }
        if (at >= data.size()) throw FormatError("glyph data cut off");
        const std::uint8_t count = data[at++];
        if (at + count > data.size()) throw FormatError("glyph data cut off");
        auto& row = rows.back();
        row.resize(row.size() + skip, kFontEmpty);
        for (int i = 0; i < count; ++i) {
            const std::uint8_t v = data[at++];
            if (v < kFontLetter || v > kFontShadow) throw FormatError("glyph pixel " + std::to_string(v));
            row.push_back(v);
        }
    }
    return rows;
}

// The first and last row holding letter or outline pixels, or {-1, -1}.
std::pair<int, int> ink_rows(const Font& font, std::uint8_t code) {
    const auto& g = font.glyphs[code];
    int first = -1;
    int last = -1;
    for (int y = 0; y < font.height; ++y) {
        for (int x = 0; x < g.width; ++x) {
            const auto v = g.pixels[static_cast<std::size_t>(y * g.width + x)];
            if (v == kFontLetter || v == kFontOutline) {
                if (first < 0) first = y;
                last = y;
                break;
            }
        }
    }
    return {first, last};
}

}  // namespace

Font parse_font(Bytes bytes) {
    const auto top = parse_chunks(bytes);
    if (top.empty() || top.front().name != "CHARSET") throw FormatError("no CHARSET chunk");
    const auto parts = children(top.front());
    const Chunk* head = find(parts, "HEAD");
    const Chunk* body = find(parts, "BODY");
    if (!head || !body || head->data.size() < 16 + 256 * 8) throw FormatError("no HEAD or BODY");
    Font font;
    font.head_a = read_u16(head->data, 0);
    font.head_b = read_u16(head->data, 2);
    std::size_t at = 0;
    for (std::size_t code = 0; code < 256; ++code) {
        const auto advance = static_cast<int>(read_u32(head->data, 16 + code * 8));
        const auto size = read_u32(head->data, 16 + code * 8 + 4);
        if (size == 0) continue;
        if (advance <= 0 || advance > 256 || at + size > body->data.size()) throw FormatError("glyph " + std::to_string(code) + " out of range");
        const auto rows = decode_rows(body->data.subspan(at, size));
        at += size;
        const int height = static_cast<int>(rows.size());
        if (font.height == 0) font.height = height;
        if (height != font.height) throw FormatError("glyph " + std::to_string(code) + " has " + std::to_string(height) + " rows");
        Glyph& glyph = font.glyphs[code];
        glyph.advance = advance;
        glyph.width = advance;
        for (const auto& row : rows) glyph.width = std::max(glyph.width, static_cast<int>(row.size()));
        if (glyph.width > advance + 2) throw FormatError("glyph " + std::to_string(code) + " much wider than its advance");
        for (auto row : rows) {
            row.resize(static_cast<std::size_t>(glyph.width), kFontEmpty);
            glyph.pixels.insert(glyph.pixels.end(), row.begin(), row.end());
        }
    }
    if (font.height == 0) throw FormatError("font without glyphs");
    const auto x_rows = ink_rows(font, 'x');
    const auto h_rows = ink_rows(font, 'H');
    font.baseline = x_rows.second >= 0 ? x_rows.second + 1 : font.height;
    font.cap_top = h_rows.first >= 0 ? h_rows.first : 0;
    return font;
}

Font load_font(const std::filesystem::path& path) {
    const auto bytes = read_file(path);
    try {
        return parse_font(bytes);
    } catch (const FormatError& error) {
        throw FormatError(path.string() + ": " + error.what());
    }
}

}  // namespace a1503::assets
