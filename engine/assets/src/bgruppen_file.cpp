// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/bgruppen_file.hpp"

#include "a1503/assets/chunk_file.hpp"

#include <charconv>
#include <cstdlib>
#include <optional>

namespace a1503::assets {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

std::optional<std::array<int, 3>> price_levels(std::string_view list) {
    std::array<int, 3> levels{};
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const auto comma = list.find(',');
        if ((comma == std::string_view::npos) != (i == levels.size() - 1)) return std::nullopt;
        const auto item = trim(list.substr(0, comma));
        if (item.empty()) return std::nullopt;
        const auto end = item.data() + item.size();
        const auto parsed = std::from_chars(item.data(), end, levels[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
        if (comma != std::string_view::npos) list.remove_prefix(comma + 1);
    }
    return levels;
}

template <typename T>
std::vector<T> numbers(std::string_view list) {
    std::vector<T> out;
    while (!list.empty()) {
        const auto comma = list.find(',');
        const std::string item(trim(list.substr(0, comma)));
        if (!item.empty()) out.push_back(static_cast<T>(std::strtod(item.c_str(), nullptr)));
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
    }
    return out;
}

}  // namespace

const PeopleClass* BGruppen::find_class(std::string_view name) const {
    for (const auto& c : classes) {
        if (c.name == name) return &c;
    }
    return nullptr;
}

BGruppen parse_bgruppen(std::string_view text) {
    BGruppen out;
    std::string section;
    std::string ware;
    while (!text.empty()) {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (const auto comment = line.find(';'); comment != std::string_view::npos) line = line.substr(0, comment);
        line = trim(line);
        if (line.empty()) continue;
        if (line.front() == '[') {
            section = std::string(line);
            continue;
        }
        const auto colon = line.find(':');
        if (colon == std::string_view::npos) continue;
        const auto key = trim(line.substr(0, colon));
        const auto value = trim(line.substr(colon + 1));
        if (section == "[WAREN]") {
            if (key == "Id") ware = std::string(value);
            if (key == "Preis" && !ware.empty()) out.prices[ware] = std::atoi(std::string(value).c_str());
            if (key == "PreisLevel" && !ware.empty()) {
                if (const auto levels = price_levels(value)) out.retail_price_levels[ware] = *levels;
            }
            if (key == "Bonus" && !ware.empty()) {
                const auto comma = value.find(',');
                if (comma == std::string_view::npos) continue;
                const int coins = std::atoi(std::string(trim(value.substr(0, comma))).c_str());
                auto names = value.substr(comma + 1);
                constexpr std::array<std::string_view, 6> climates{"POLAR", "TUNDRA", "NORD", "PRAERIE", "DSCHUNGEL", "STEPPE"};
                while (!names.empty()) {
                    const auto bar = names.find('|');
                    for (std::size_t c = 0; c < climates.size(); ++c) {
                        if (trim(names.substr(0, bar)) == climates[c]) out.retail_bonuses[ware][c] += coins;
                    }
                    names = bar == std::string_view::npos ? std::string_view{} : names.substr(bar + 1);
                }
            }
        } else if (section == "[BAUSTUFEN]") {
            const auto comma = value.find(',');
            if (comma == std::string_view::npos) continue;
            const std::string name(trim(value.substr(0, comma)));
            const auto rest = numbers<int>(value.substr(comma + 1));
            if (key == "Stufe" && rest.size() >= 2) out.levels[name] = BuildingLevel{rest[0], rest[1]};
            if (key == "Wissen" && !rest.empty() && rest.front() > 0) out.knowledge_caps[name] = rest.front();
        } else if (section == "[BGRUPPE]") {
            if (key == "BGruppeNr") {
                out.classes.push_back(PeopleClass{});
                out.classes.back().name = std::string(value);
                continue;
            }
            if (out.classes.empty()) continue;
            auto& c = out.classes.back();
            if (key == "Wohnmax") c.max_inhabitants = std::atoi(std::string(value).c_str());
            if (key == "NoUpgrade") c.no_upgrade = value == "TRUE";
            if (key == "NoDowngrade") c.no_downgrade = value == "TRUE";
            if (key == "NahrungTab") c.food_moods = numbers<int>(value);
            if (key == "BedarfTab") c.goods_moods = numbers<int>(value);
            if (key == "InfraTab") c.building_moods = numbers<int>(value);
            if (key == "VermehrTab") c.growth = numbers<double>(value);
            if (key == "Ware") c.needs.push_back(Need{std::string(value), 0, {}, false});
            if (!c.needs.empty()) {
                if (key == "Menge") c.needs.back().amount = std::strtod(std::string(value).c_str(), nullptr);
                if (key == "Priority") c.needs.back().priority = std::string(value);
                if (key == "Force") c.needs.back().force = value == "TRUE";
            }
        }
    }
    return out;
}

BGruppen load_bgruppen(const std::filesystem::path& path) {
    const auto bytes = read_file(path);
    return parse_bgruppen(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

}  // namespace a1503::assets
