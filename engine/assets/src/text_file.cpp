// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/text_file.hpp"

#include "a1503/assets/chunk_file.hpp"

#include <array>
#include <charconv>

namespace a1503::assets {

namespace {

// Code points of Windows-1252 0x80..0x9F (0 = undefined, kept as U+FFFD).
constexpr std::array<char32_t, 32> kHigh = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
    0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

void append_utf8(std::string& out, char32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

}  // namespace

std::string cp1252_to_utf8(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        char32_t cp = byte;
        if (byte >= 0x80 && byte < 0xA0) cp = kHigh[byte - 0x80] ? kHigh[byte - 0x80] : char32_t{0xFFFD};
        append_utf8(out, cp);
    }
    return out;
}

std::string utf8_to_cp1252(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto b = static_cast<unsigned char>(text[i]);
        char32_t cp = 0xFFFD;
        std::size_t n = 1;
        if (b < 0x80) {
            cp = b;
        } else if ((b & 0xE0) == 0xC0) {
            n = 2;
        } else if ((b & 0xF0) == 0xE0) {
            n = 3;
        } else if ((b & 0xF8) == 0xF0) {
            n = 4;
        }
        if (n > 1) {
            if (i + n <= text.size()) {
                cp = b & (0x7F >> n);
                for (std::size_t k = 1; k < n; ++k) cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
            } else {
                n = text.size() - i;
            }
        }
        i += n;
        if (cp < 0x80 || (cp >= 0xA0 && cp < 0x100)) {
            out += static_cast<char>(cp);
            continue;
        }
        char byte = '?';
        for (std::size_t k = 0; k < 32; ++k) {
            if (kHigh[k] && kHigh[k] == cp) byte = static_cast<char>(0x80 + k);
        }
        out += byte;
    }
    return out;
}

TextFile TextFile::parse(std::string_view text) {
    TextFile file;
    std::vector<std::string>* current = nullptr;
    while (!text.empty()) {
        auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
            current = &file.sections_[std::string(line.substr(1, line.size() - 2))];
            continue;
        }
        if (current) current->push_back(cp1252_to_utf8(line));
    }
    return file;
}

TextFile TextFile::load(const std::filesystem::path& path) {
    const auto bytes = read_file(path);
    return parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

const std::vector<std::string>* TextFile::section(std::string_view name) const {
    const auto it = sections_.find(name);
    return it == sections_.end() ? nullptr : &it->second;
}

std::string TextFile::line(std::string_view section_name, std::size_t index, std::string_view fallback) const {
    const auto* lines = section(section_name);
    if (!lines || index >= lines->size()) return std::string(fallback);
    return (*lines)[index];
}

std::optional<std::string> TextFile::entry(std::string_view section_name, int id) const {
    const auto* lines = section(section_name);
    if (!lines) return std::nullopt;
    for (const auto& line : *lines) {
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        int value = 0;
        const auto [ptr, ec] = std::from_chars(line.data(), line.data() + colon, value);
        if (ec == std::errc{} && ptr == line.data() + colon && value == id) return line.substr(colon + 1);
    }
    return std::nullopt;
}

}  // namespace a1503::assets
