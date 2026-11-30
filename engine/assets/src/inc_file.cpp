// SPDX-License-Identifier: GPL-3.0-or-later
#include "o1503/assets/inc_file.hpp"

#include <charconv>

namespace o1503::assets {

std::vector<IncEntry> parse_inc(Bytes bytes) {
    const auto top = parse_chunks(bytes);
    const Chunk* root = find_root(top);
    if (!root) throw FormatError("no ANNO chunk");
    const auto parts = children(*root);
    const Chunk* access = find(parts, "ACCESS");
    if (!access) throw FormatError("no ACCESS chunk");

    std::vector<IncEntry> entries;
    const auto* text = reinterpret_cast<const char*>(access->data.data());
    std::string_view rest(text, access->data.size());
    while (!rest.empty()) {
        const auto end = rest.find('\0');
        const std::string_view entry = rest.substr(0, end);
        rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
        if (entry.empty()) continue;
        const auto comma = entry.rfind(',');
        if (comma == std::string_view::npos) throw FormatError("ACCESS entry without id");
        IncEntry item;
        item.name = std::string(entry.substr(0, comma));
        const auto id = entry.substr(comma + 1);
        const auto [ptr, ec] = std::from_chars(id.data(), id.data() + id.size(), item.texture_id);
        if (ec != std::errc{} || ptr != id.data() + id.size()) throw FormatError("ACCESS entry with a bad id");
        entries.push_back(std::move(item));
    }
    return entries;
}

std::vector<IncEntry> load_inc(const std::filesystem::path& path) {
    const auto bytes = read_file(path);
    try {
        return parse_inc(bytes);
    } catch (const FormatError& error) {
        throw FormatError(path.string() + ": " + error.what());
    }
}

}  // namespace o1503::assets
