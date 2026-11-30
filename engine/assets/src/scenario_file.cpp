// SPDX-License-Identifier: GPL-3.0-or-later
#include "o1503/assets/scenario_file.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cstring>
#include <utility>

namespace o1503::assets {

namespace {

// A mini-chunk at `at`: 6-byte name, uint16 length; or 0xFF00, then the uint16 length and the content
// 10 bytes after the name. False if it does not fit.
bool mini_chunk(Bytes data, std::size_t at, std::size_t& body, std::size_t& length) {
    if (at + 8 > data.size()) return false;
    length = read_u16(data, at + 6);
    body = at + 8;
    if (length == 0xFF00) {
        if (at + 10 > data.size()) return false;
        length = read_u16(data, at + 8);
        body = at + 10;
    }
    return body + length <= data.size();
}

bool is_mini_name(Bytes data, std::size_t at) {
    if (at + 6 > data.size() || data[at] == 0) return false;
    for (std::size_t i = 0; i < 6; ++i) {
        const auto c = data[at + i];
        if (c == 0) {
            for (std::size_t j = i; j < 6; ++j) {
                if (data[at + j] != 0) return false;
            }
            return i >= 2;
        }
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

std::string mini_name(Bytes data, std::size_t at) {
    std::size_t n = 0;
    while (n < 6 && data[at + n] != 0) ++n;
    return std::string(reinterpret_cast<const char*>(data.data() + at), n);
}

// Calls `visit(name, body, length)` for the consecutive mini-chunks from `at` to `end`.
template <typename Visit>
void for_each_mini(Bytes data, std::size_t at, std::size_t end, Visit visit) {
    while (at < end && is_mini_name(data, at)) {
        std::size_t body = 0;
        std::size_t length = 0;
        if (!mini_chunk(data, at, body, length) || body + length > end) break;
        visit(mini_name(data, at), body, length);
        at = body + length;
    }
}

std::string text_at(Bytes data, std::size_t at, std::size_t max) {
    std::size_t n = 0;
    while (n < max && at + n < data.size() && data[at + n] != 0) ++n;
    return std::string(reinterpret_cast<const char*>(data.data() + at), n);
}

// Names of ships, players and cities: Windows-1252 in the files, UTF-8 for us.
std::string name_at(Bytes data, std::size_t at, std::size_t max) { return cp1252_to_utf8(text_at(data, at, max)); }

void parse_crew(Bytes data, std::vector<CrewMember>& crew) {
    for_each_mini(data, 0, data.size(), [&](const std::string& name, std::size_t at, std::size_t size) {
        constexpr std::size_t prefix_size = 6;
        if (name != "ENTRY" || size < prefix_size) return;
        CrewMember member;
        member.number = read_u16(data, at);
        member.figure = read_u16(data, at + 2);
        member.third_word = read_u16(data, at + 4);
        for_each_mini(data, at + prefix_size, at + size, [&](const std::string& tag, std::size_t body, std::size_t length) {
            if (tag != "PRIVAT") return;
            const auto private_data = data.subspan(body, length);
            for_each_mini(private_data, 0, private_data.size(), [&](const std::string& key, std::size_t start, std::size_t count) {
                if (key == "CREW") parse_crew(private_data.subspan(start, count), member.crew);
            });
        });
        crew.push_back(std::move(member));
    });
}

}  // namespace

std::vector<Unit> find_units(Bytes spieler) {
    std::vector<Unit> units;
    const std::string_view text(reinterpret_cast<const char*>(spieler.data()), spieler.size());
    for (const auto& [tag, kind] : {std::pair{std::string_view("SCHIFF"), UnitKind::Ship},
                                    std::pair{std::string_view("SOLDAT"), UnitKind::Soldier}}) {
        for (auto at = text.find(tag); at != std::string_view::npos; at = text.find(tag, at + 1)) {
            std::size_t body = 0;
            std::size_t length = 0;
            if (!mini_chunk(spieler, at, body, length) || length < 20) continue;
            if (text.substr(body + 16, 4) != "HEAD") continue;
            Unit unit;
            unit.kind = kind;
            unit.figure = read_u16(spieler, body + 2);
            unit.player = spieler[body + 4];
            unit.direction = spieler[body + 5];
            float x = 0;
            float y = 0;
            std::memcpy(&x, spieler.data() + body + 8, 4);  // little-endian floats, as on every target
            std::memcpy(&y, spieler.data() + body + 12, 4);
            unit.x = x;
            unit.y = y;
            if (kind == UnitKind::Ship) {
                const auto content = text.substr(body, length);
                if (const auto name = content.find(std::string_view("NAME\0\0", 6)); name != std::string_view::npos) {
                    std::size_t nbody = 0;
                    std::size_t nlength = 0;
                    if (mini_chunk(spieler, body + name, nbody, nlength)) unit.name = name_at(spieler, nbody, nlength);
                }
                // The mini-chunks after the first 16 bytes: HEAD, WAREN, PRIVAT.
                for (std::size_t at_chunk = body + 16; at_chunk + 8 <= body + length;) {
                    std::size_t cbody = 0;
                    std::size_t clength = 0;
                    if (!mini_chunk(spieler, at_chunk, cbody, clength) || cbody + clength > body + length) break;
                    if (text.substr(at_chunk, 6) == std::string_view("WAREN\0", 6)) {
                        unit.holds = static_cast<int>(clength / 8);
                        for (std::size_t h = 0; h + 8 <= clength; h += 8) {
                            const int ware = read_u16(spieler, cbody + h);
                            const int tons = read_u16(spieler, cbody + h + 2);
                            if (tons > 0) unit.cargo.push_back(Unit::Hold{ware, tons});
                        }
                    }
                    at_chunk = cbody + clength;
                }
            }
            units.push_back(std::move(unit));
        }
    }
    return units;
}

std::vector<TerritoryBlock> parse_territory(Bytes id3) {
    std::vector<TerritoryBlock> blocks;
    std::size_t at = 0;
    while (at < id3.size()) {
        if (at + 4 > id3.size()) throw FormatError("territory block cut off");
        const auto y = read_u16(id3, at + 2);
        TerritoryBlock block;
        block.x = read_u16(id3, at);
        block.y = (y & 0x3FFF) * 2;  // stored as half the field row
        at += 4;
        if (y & 0x4000) {
            if (at + 8 > id3.size()) throw FormatError("territory rows cut off");
            block.mask = 0;
            for (int row = 0; row < 8; ++row) block.mask |= static_cast<std::uint64_t>(id3[at + static_cast<std::size_t>(row)]) << (row * 8);
            at += 8;
        }
        blocks.push_back(block);
    }
    return blocks;
}

std::vector<std::string> parse_ware_types(Bytes data) {
    std::vector<std::string> names;
    std::size_t at = 0;
    while (at + 2 < data.size()) {
        const auto id = read_u16(data, at);
        if (id != names.size()) throw FormatError("ware " + std::to_string(names.size()) + " has id " + std::to_string(id));
        names.push_back(text_at(data, at + 2, data.size() - at - 2));
        at += 3 + names.back().size();
    }
    return names;
}

std::vector<std::string> ware_display_names(const std::vector<std::string>& ware_types, const TextFile& texts) {
    std::vector<std::string> translated;
    for (const char* section : {"WARE_ROHSTOFF", "WARE_BEDARF", "WARE_BAUMAT", "WARE_WAFFEN"}) {
        if (const auto* lines = texts.section(section)) translated.insert(translated.end(), lines->begin(), lines->end());
    }
    std::vector<std::string> names = ware_types;
    std::size_t next = 0;
    for (auto& name : names) {
        if (name == "UNUSED") continue;
        if (next < translated.size()) name = translated[next];
        ++next;
    }
    return names;
}

bool City::owns(int fx, int fy) const {
    for (const auto& block : territory) {
        const int c = fx - block.x;
        const int r = fy - block.y;
        if (c >= 0 && c < 8 && r >= 0 && r < 8 && ((block.mask >> (r * 8 + c)) & 1)) return true;
    }
    return false;
}

std::vector<City> find_cities(Bytes spieler, int player) {
    std::vector<City> cities;
    const std::string_view text(reinterpret_cast<const char*>(spieler.data()), spieler.size());
    for (auto at = text.find("STADT2"); at != std::string_view::npos; at = text.find("STADT2", at + 1)) {
        std::size_t body = 0;
        std::size_t length = 0;
        if (!mini_chunk(spieler, at, body, length) || length < 6 + 8) continue;
        if (text.substr(body + 6, 5) != "HEAD2") continue;
        City city;
        city.player = player;
        city.number = read_u16(spieler, body);
        city.x = read_u16(spieler, body + 2);
        city.y = read_u16(spieler, body + 4);
        for_each_mini(spieler, body + 6, body + length, [&](const std::string& name, std::size_t content, std::size_t size) {
            if (name == "HEAD2" && size >= 36) {
                city.name = name_at(spieler, content + 4, 32);
            } else if (name == "ID3") {
                city.territory = parse_territory(spieler.subspan(content, size));
            } else if (name == "WARE") {
                city.stock.assign(size / 8, 0);
                for (std::size_t i = 0; i < size / 8; ++i) {
                    const auto ware = read_u16(spieler, content + i * 8);
                    if (ware < city.stock.size()) city.stock[ware] = read_u16(spieler, content + i * 8 + 2);
                }
            } else if (name == "PROD") {
                for_each_mini(spieler, content, content + size, [&](const std::string& entry, std::size_t at, std::size_t length) {
                    if (entry != "ENTRY" || length < 4) return;
                    CityBuilding building;
                    building.x = read_u16(spieler, at);
                    building.y = read_u16(spieler, at + 2);
                    for_each_mini(spieler, at + 4, at + length, [&](const std::string& inner, std::size_t i, std::size_t n) {
                        if (inner == "KONTID" && n >= 2) {
                            building.warehouse = read_u16(spieler, i);
                        } else if (inner == "CREW") {
                            parse_crew(spieler.subspan(i, n), building.crew);
                        } else if (inner == "SLICE" && n == 8) {
                            building.slice = {std::bit_cast<float>(read_u32(spieler, i)),
                                              std::bit_cast<float>(read_u32(spieler, i + 4))};
                        }
                    });
                    city.buildings.push_back(std::move(building));
                });
            } else if (name == "VK" || name == "EK") {
                auto& list = name == "VK" ? city.sells : city.buys;
                for (std::size_t i = content; i + 8 <= content + size; i += 8) {
                    if (const auto ware = read_u16(spieler, i + 2)) {
                        list.push_back({read_u16(spieler, i), ware, read_u16(spieler, i + 4), read_u16(spieler, i + 6)});
                    }
                }
            }
        });
        cities.push_back(std::move(city));
    }
    return cities;
}

const Player* Scenario::player(int number) const {
    for (const auto& p : players) {
        if (p.number == number) return &p;
    }
    return nullptr;
}

int Scenario::owner(int island, int fx, int fy) const {
    for (const auto& city : cities) {
        if (city.island == island && city.owns(fx, fy)) return city.player;
    }
    return -1;
}

Scenario parse_scenario(Bytes bytes) {
    const auto top = parse_chunks_lenient(bytes);
    const Chunk* root = find_root(top);
    if (!root) throw FormatError("no ANNO chunk");
    const auto level1 = parse_chunks_lenient(root->data, root->offset + kChunkHeaderSize);
    const Chunk* scene = find(level1, "SCENE");
    if (!scene) throw FormatError("no SCENE chunk");

    Scenario scenario;
    for (const auto& chunk : parse_chunks_lenient(scene->data, scene->offset + kChunkHeaderSize)) {
        if (chunk.name == "HEAD") {
            scenario.width = static_cast<int>(read_u32(chunk.data, 0));
            scenario.height = static_cast<int>(read_u32(chunk.data, 4));
        } else if (chunk.name == "INSEL5") {
            scenario.islands.push_back(parse_insel5(chunk));
        } else if (chunk.name == "INSELLNK") {
            if (chunk.data.size() < 12) throw FormatError("INSELLNK too short");
            IslandLink link;
            link.x = read_u16(chunk.data, 0);
            link.y = read_u16(chunk.data, 2);
            link.width = read_u16(chunk.data, 4);
            link.height = read_u16(chunk.data, 6);
            link.value = read_u32(chunk.data, 8);
            const auto text = chunk.data.subspan(12);
            std::size_t length = 0;
            while (length < text.size() && text[length] != 0) ++length;
            link.path.assign(reinterpret_cast<const char*>(text.data()), length);
            scenario.links.push_back(std::move(link));
        } else if (chunk.name == "WARETYPE") {
            scenario.ware_types = parse_ware_types(chunk.data);
        } else if (chunk.name == "SPIELER") {
            if (chunk.data.size() < 8) continue;
            const int number = static_cast<int>(read_u32(chunk.data, 4));
            // The first chunk of a player starts with HEAD.
            if (is_mini_name(chunk.data, 8) && mini_name(chunk.data, 8) == "HEAD") {
                Player player;
                player.number = number;
                for_each_mini(chunk.data, 8, chunk.data.size(), [&](const std::string& name, std::size_t at, std::size_t size) {
                    if (name == "HEAD" && size >= 80) {
                        player.kind = static_cast<int>(read_u32(chunk.data, at));
                        player.money = read_u32(chunk.data, at + 4);
                        player.name = name_at(chunk.data, at + 8, 64);
                        const int colour = chunk.data[at + 76];
                        if (colour >= 1 && colour <= static_cast<int>(kPlayerColours.size())) player.colour = colour - 1;
                    } else if (name == "VOLK") {
                        player.people = text_at(chunk.data, at, size);
                    } else if (name == "ALIAS") {
                        player.alias = name_at(chunk.data, at, size);
                    }
                });
                scenario.players.push_back(std::move(player));
            }
            for (auto& unit : find_units(chunk.data)) scenario.units.push_back(std::move(unit));
            for (auto& city : find_cities(chunk.data, number)) scenario.cities.push_back(std::move(city));
        }
    }
    if (scenario.width <= 0 || scenario.height <= 0 || scenario.width > 4096 || scenario.height > 4096) {
        throw FormatError("implausible world size " + std::to_string(scenario.width) + "x" + std::to_string(scenario.height));
    }
    auto inside = [&](int x, int y, int w, int h) { return x >= 0 && y >= 0 && x + w <= scenario.width && y + h <= scenario.height; };
    for (const auto& island : scenario.islands) {
        if (!inside(island.x, island.y, island.width, island.height)) throw FormatError("island outside the world");
    }
    for (const auto& link : scenario.links) {
        if (!inside(link.x, link.y, link.width, link.height)) throw FormatError("island link outside the world");
    }
    for (auto& city : scenario.cities) {
        for (std::size_t i = 0; i < scenario.islands.size(); ++i) {
            const auto& island = scenario.islands[i];
            if (city.x >= island.x && city.y >= island.y && city.x < island.x + island.width && city.y < island.y + island.height) {
                city.island = static_cast<int>(i);
                break;
            }
        }
    }
    return scenario;
}

Scenario load_scenario(const std::filesystem::path& path) {
    const auto bytes = read_file(path);
    try {
        return parse_scenario(bytes);
    } catch (const FormatError& error) {
        throw FormatError(path.string() + ": " + error.what());
    }
}

std::string link_climate_folder(const IslandLink& link) {
    std::string path = link.path;
    std::replace(path.begin(), path.end(), '\\', '/');
    std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // "islands/<climate>/<file>"
    const auto first = path.find('/');
    if (first == std::string::npos) return {};
    const auto second = path.find('/', first + 1);
    if (second == std::string::npos) return {};
    return path.substr(first + 1, second - first - 1);
}

}  // namespace o1503::assets
