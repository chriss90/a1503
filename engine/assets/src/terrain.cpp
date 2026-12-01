// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/terrain.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <cmath>
#include <queue>
#include <tuple>

namespace a1503::assets {

TerrainCell decode_gfx(std::uint16_t gfx) {
    TerrainCell cell;
    const auto texture = static_cast<std::uint16_t>(gfx >> 8);
    const int index = (gfx & 0xFF) >> 2;
    cell.texture = texture == 0 ? kSeaTexture : texture;
    cell.column = index / 8;
    cell.row = index % 8;
    cell.rotation = gfx & 3;
    cell.valid = cell.column < kCellsPerTexture && cell.row < kCellsPerTexture;
    return cell;
}

TerrainCell terrain_cell(const Island& island, int x, int y) {
    const std::uint16_t gfx = island.gfx_at(x, y);
    TerrainCell cell = decode_gfx(gfx);
    if (gfx == 0) {
        // From the world position, so the open sea of all islands and around them forms one pattern.
        cell.column = (island.x + x) % 3;
        cell.row = (island.y + y) % 3;
    }
    return cell;
}

float corner_height(const Island& island, int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= island.width || cy >= island.height) return 0;
    return island.height_at(cx, cy);
}

float corner_light(const Island& island, int cx, int cy) {
    // Rise towards the south-east over two fields; ground rising away from the light faces it.
    const float dx = corner_height(island, cx + 1, cy) - corner_height(island, cx - 1, cy);
    const float dy = corner_height(island, cx, cy + 1) - corner_height(island, cx, cy - 1);
    constexpr float kPerUnit = 0.006f;  // a step of 16 between neighbours (32 over two) = about 0.19
    return std::clamp(kFlatLight + (dx + dy) * kPerUnit, 0.45f, 1.0f);
}

// A low corner belongs to the coast only if water can reach it from the sea.
std::vector<bool> coastal_corners(int width, int height, std::span<const float> heights) {
    std::vector<bool> coastal(heights.size());
    std::vector<std::pair<int, int>> queue;
    const auto visit = [&](int x, int y) {
        const auto i = static_cast<std::size_t>(y * (width + 1) + x);
        if (!coastal[i] && heights[i] < kShallowHeight) {
            coastal[i] = true;
            queue.emplace_back(x, y);
        }
    };
    for (int x = 0; x <= width; ++x) {
        visit(x, 0);
        visit(x, height);
    }
    for (int y = 1; y < height; ++y) {
        visit(0, y);
        visit(width, y);
    }
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto [x, y] = queue[i];
        if (x > 0) visit(x - 1, y);
        if (x < width) visit(x + 1, y);
        if (y > 0) visit(x, y - 1);
        if (y < height) visit(x, y + 1);
    }
    return coastal;
}

namespace {

constexpr std::array<std::pair<int, int>, 6> kBedSteps{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}}};

void route_currents(std::vector<RiverCorner>& water, std::span<const float> bed, int stride) {
    // All sea contacts in a channel have the same head. Solving across the whole
    // connected channel allows a shared feeder to supply several outlets.
    struct Link {
        int node;
        int dx, dy;
        double conductance;
    };
    struct Node {
        int corner;
        std::vector<Link> links;
        double diagonal = 0;
    };
    std::vector<Node> graph;
    std::vector<int> node_at(water.size(), -1);
    for (std::size_t i = 0; i < water.size(); ++i) {
        if (water[i].level <= bed[i] || water[i].downstream < 0) continue;
        node_at[i] = static_cast<int>(graph.size());
        graph.push_back({static_cast<int>(i), {}, 0});
    }
    const int rows = static_cast<int>(water.size()) / stride;
    for (auto& node : graph) {
        const int x = node.corner % stride, y = node.corner / stride;
        for (const auto& [dx, dy] : kBedSteps) {
            const int nx = x + dx, ny = y + dy;
            if (nx < 0 || nx >= stride || ny < 0 || ny >= rows) continue;
            const auto corner = static_cast<std::size_t>(ny * stride + nx);
            const int next = node_at[corner];
            if (next < 0 && water[corner].distance != 0) continue;
            const double conductance = dx && dy ? 0.70710678118 : 1;
            node.links.push_back({next, dx, dy, conductance});
            node.diagonal += conductance;
        }
    }

    std::vector<bool> visited(graph.size());
    std::vector<double> head(graph.size()), residual(graph.size()), search(graph.size()), applied(graph.size());
    for (std::size_t start = 0; start < graph.size(); ++start) {
        if (visited[start]) continue;
        std::vector<std::size_t> channel{start};
        visited[start] = true;
        const auto rank = [&](std::size_t i) {
            const auto corner = static_cast<std::size_t>(graph[i].corner);
            // Where the bed is flat, prefer a channel end over the midpoint between two mouths.
            return std::tuple{bed[corner], graph[i].links.size() == 1, water[corner].distance};
        };
        std::size_t source = start;
        for (std::size_t i = 0; i < channel.size(); ++i) {
            const auto node = channel[i];
            if (rank(node) > rank(source)) source = node;
            for (const auto& link : graph[node].links) {
                if (link.node < 0) continue;
                const auto next = static_cast<std::size_t>(link.node);
                if (visited[next]) continue;
                visited[next] = true;
                channel.push_back(next);
            }
        }

        // A wide mouth can touch several adjacent sea corners. Keep the existing
        // downhill directions if all the contacts form just one mouth.
        std::vector<int> contacts;
        for (const auto i : channel) {
            for (const auto& link : graph[i].links) {
                if (link.node < 0) contacts.push_back(graph[i].corner + link.dy * stride + link.dx);
            }
        }
        std::sort(contacts.begin(), contacts.end());
        contacts.erase(std::unique(contacts.begin(), contacts.end()), contacts.end());
        std::vector<int> mouth(contacts.size(), -1);
        int mouths = 0;
        for (std::size_t start_contact = 0; start_contact < contacts.size(); ++start_contact) {
            if (mouth[start_contact] >= 0) continue;
            std::vector<int> shore{contacts[start_contact]};
            mouth[start_contact] = mouths;
            for (std::size_t i = 0; i < shore.size(); ++i) {
                const int x = shore[i] % stride, y = shore[i] / stride;
                for (const auto& [dx, dy] : kBedSteps) {
                    if (x + dx < 0 || x + dx >= stride) continue;
                    const int next = (y + dy) * stride + x + dx;
                    const auto found = std::lower_bound(contacts.begin(), contacts.end(), next);
                    if (found == contacts.end() || *found != next) continue;
                    const auto j = static_cast<std::size_t>(found - contacts.begin());
                    if (mouth[j] >= 0) continue;
                    mouth[j] = mouths;
                    shore.push_back(next);
                }
            }
            ++mouths;
        }
        if (mouths < 2) {
            for (const auto i : channel) {
                const int from = graph[i].corner;
                int to = from;
                for (int step = 0; step < 3; ++step) {
                    const int next = water[static_cast<std::size_t>(to)].downstream;
                    if (next < 0) break;
                    to = next;
                }
                const float dx = static_cast<float>(to % stride - from % stride);
                const float dy = static_cast<float>(to / stride - from / stride);
                auto& current = water[static_cast<std::size_t>(from)];
                const float scale = std::min(1.0f, current.distance) / std::hypot(dx, dy);
                current.flow_x = dx * scale;
                current.flow_y = dy * scale;
            }
            continue;
        }

        // Find the parts of the channel that run between mouths. An inland feeder
        // branches away from this network, even when its bed is as flat as the delta.
        std::vector<int> from_mouth(graph.size(), -1);
        std::vector<int> closest(static_cast<std::size_t>(mouths), -1);
        const auto outlet_group = [&](const Node& node, const Link& link) {
            const int corner = node.corner + link.dy * stride + link.dx;
            const auto found = std::lower_bound(contacts.begin(), contacts.end(), corner);
            return mouth[static_cast<std::size_t>(found - contacts.begin())];
        };
        std::vector<int> queue;
        for (const auto i : channel) {
            for (const auto& link : graph[i].links) {
                if (link.node >= 0 || outlet_group(graph[i], link) != 0) continue;
                from_mouth[i] = static_cast<int>(i);
                queue.push_back(static_cast<int>(i));
                break;
            }
        }
        for (std::size_t j = 0; j < queue.size(); ++j) {
            const int index = queue[j];
            const auto i = static_cast<std::size_t>(index);
            for (const auto& link : graph[i].links) {
                if (link.node >= 0) {
                    const auto next = static_cast<std::size_t>(link.node);
                    if (from_mouth[next] >= 0) continue;
                    from_mouth[next] = index;
                    queue.push_back(link.node);
                } else {
                    auto& contact = closest[static_cast<std::size_t>(outlet_group(graph[i], link))];
                    if (contact < 0) contact = index;
                }
            }
        }
        std::vector<int> inland(graph.size(), -1);
        queue.clear();
        for (const auto contact : closest) {
            for (int i = contact; i >= 0 && inland[static_cast<std::size_t>(i)] < 0;
                 i = from_mouth[static_cast<std::size_t>(i)]) {
                inland[static_cast<std::size_t>(i)] = 0;
                queue.push_back(i);
            }
        }
        for (std::size_t j = 0; j < queue.size(); ++j) {
            const auto i = static_cast<std::size_t>(queue[j]);
            for (const auto& link : graph[i].links) {
                if (link.node < 0) continue;
                const auto next = static_cast<std::size_t>(link.node);
                if (inland[next] >= 0) continue;
                inland[next] = inland[i] + 1;
                queue.push_back(link.node);
            }
        }
        for (const auto i : channel) {
            if (std::tuple{inland[i], rank(i)} > std::tuple{inland[source], rank(source)}) source = i;
        }

        // Inject water at the upstream end. The grounded graph Laplacian enforces
        // conservation at every other corner, including forks on a flat river bed.
        residual[source] = search[source] = 1;
        double error = 1;
        for (std::size_t iteration = 0; iteration < 2 * channel.size() && error > 1e-14; ++iteration) {
            double denominator = 0;
            for (const auto i : channel) {
                double value = graph[i].diagonal * search[i];
                for (const auto& link : graph[i].links) {
                    if (link.node >= 0) value -= link.conductance * search[static_cast<std::size_t>(link.node)];
                }
                applied[i] = value;
                denominator += search[i] * value;
            }
            if (denominator <= 0) break;
            const double scale = error / denominator;
            double remaining = 0;
            for (const auto i : channel) {
                head[i] += scale * search[i];
                residual[i] -= scale * applied[i];
                remaining += residual[i] * residual[i];
            }
            for (const auto i : channel) search[i] = residual[i] + (remaining / error) * search[i];
            error = remaining;
        }

        for (const auto i : channel) {
            double x = 0, y = 0;
            for (const auto& link : graph[i].links) {
                const double other = link.node < 0 ? 0 : head[static_cast<std::size_t>(link.node)];
                const double drop = head[i] - other;
                // Include both arriving and departing water in the local velocity.
                const double flux = drop * link.conductance * link.conductance;
                x += flux * link.dx;
                y += flux * link.dy;
            }
            const double speed = std::hypot(x, y);
            const double scale = 1 / std::max(0.06, speed);
            auto& current = water[static_cast<std::size_t>(graph[i].corner)];
            current.flow_x = static_cast<float>(x * scale);
            current.flow_y = static_cast<float>(y * scale);
        }
    }
}

}  // namespace

std::vector<RiverCorner> river_surface(const Island& island, std::span<const float> bed,
                                      const std::vector<bool>& coastal) {
    if (std::ranges::none_of(island.waterways, [](const auto& record) {
            return waterway_kind(record.id) == WaterwayKind::River;
        })) return {};
    const int stride = island.width + 1;
    const auto size = static_cast<std::size_t>(stride) * static_cast<std::size_t>(island.height + 1);
    if (bed.size() != size || coastal.size() != size) return {};

    struct Hint {
        float elevation = 0, weight = 0, highest = 0;
        float nearest = std::numeric_limits<float>::infinity();
        bool near_outlet = false;
    };
    std::vector<Hint> hints(size);
    std::vector<RiverCorner> surface(size);
    for (const auto& record : island.waterways) {
        if (waterway_kind(record.id) != WaterwayKind::River) continue;
        constexpr float radius = 5;
        const float elevation = static_cast<float>(record.height) + 8;
        const bool mouth = record.id == 2703 || record.id == 2704;
        const bool falls = record.id == 2702;
        const bool rapids = record.id >= 2705 && record.id <= 2707;
        for (int y = std::max(0, record.y - 3); y <= std::min(island.height, record.y + 6); ++y) {
            for (int x = std::max(0, record.x - 3); x <= std::min(island.width, record.x + 6); ++x) {
                const float dx = static_cast<float>(x - record.x) - 1.5f;
                const float dy = static_cast<float>(y - record.y) - 1.5f;
                const float square = dx * dx + dy * dy;
                if (square >= radius * radius) continue;
                const auto at = static_cast<std::size_t>(y * stride + x);
                const float weight = 1 / (1 + square * square);
                hints[at].elevation += elevation * weight;
                hints[at].weight += weight;
                hints[at].highest = std::max(hints[at].highest, elevation);
                hints[at].nearest = std::min(hints[at].nearest, square);
                hints[at].near_outlet |= mouth && square <= 16;
                if (falls || rapids) {
                    const float strength = std::max(0.0f, 1 - square / (falls ? 10.0f : 5.0f));
                    surface[at].foam = std::max(surface[at].foam, strength * (falls ? 1.0f : 0.6f));
                }
            }
        }
    }

    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> pending;
    std::vector<float> cost(size, std::numeric_limits<float>::infinity());
    std::vector<bool> passable(size), wet(size), drains_to_sea(size);
    for (std::size_t at = 0; at < size; ++at) {
        auto& hint = hints[at];
        if (hint.weight == 0) continue;
        hint.elevation /= hint.weight;
        surface[at].level = hint.elevation;
        passable[at] = coastal[at] || bed[at] < std::min(hint.elevation + 12, hint.highest + 6);
        // An authored mouth may empty into a shallow bay whose bed never reaches
        // the open-sea threshold within the footprint of the record.
        const bool at_sea = coastal[at] && (bed[at] <= 8 || (hint.near_outlet && bed[at] <= 12));
        // Distant markers can guide routing across a gap, but cannot create
        // a new source on the neighboring beach or in another depression.
        wet[at] = !at_sea && hint.nearest <= 8 && bed[at] < hint.elevation;
        if (at_sea) {
            surface[at].level = bed[at];
            cost[at] = 0;
            surface[at].distance = 0;
            pending.emplace(0, static_cast<int>(at));
        }
    }

    // Work inland from the sea, favoring a low bed and penalizing any climb in the
    // downstream direction. The diagonal is the one shared by the renderer's two triangles.
    std::vector<int> order;
    const auto route = [&](bool sea) {
        while (!pending.empty()) {
            const auto [value, index] = pending.top();
            pending.pop();
            const auto at = static_cast<std::size_t>(index);
            if (value != cost[at]) continue;
            order.push_back(index);
            drains_to_sea[at] = sea;
            const int x = index % stride, y = index / stride;
            for (const auto& [dx, dy] : kBedSteps) {
                const int nx = x + dx, ny = y + dy;
                if (nx < 0 || nx > island.width || ny < 0 || ny > island.height) continue;
                const auto next = static_cast<std::size_t>(ny * stride + nx);
                if (!passable[next] || drains_to_sea[next]) continue;
                const float length = dx && dy ? 1.41421356f : 1.0f;
                const float uphill = std::max(0.0f, bed[at] - bed[next]);
                const float shoal = std::max(0.0f, bed[next] - hints[next].elevation + 4);
                const float candidate = value + length * (1 + shoal * 0.5f) + uphill * 1.5f;
                if (candidate >= cost[next]) continue;
                cost[next] = candidate;
                surface[next].downstream = index;
                surface[next].distance = surface[at].distance + length;
                pending.emplace(candidate, static_cast<int>(next));
            }
        }
    };
    route(true);
    // Some authored mouths lead into enclosed basins. Seed the receiving lake
    // only where the terrain is low at that marker and the sea search found no outlet.
    for (std::size_t at = 0; at < size; ++at) {
        if (drains_to_sea[at] || coastal[at] || bed[at] > 16 || !hints[at].near_outlet) continue;
        cost[at] = 0;
        surface[at].distance = 0;
        surface[at].downstream = -1;
        passable[at] = true;
        wet[at] = true;
        pending.emplace(0, static_cast<int>(at));
    }
    route(false);

    // Trace the wet channel into the sea. An authored short gap is wetted only
    // along a route the height map allows. A basin without an outlet keeps its level.
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const auto at = static_cast<std::size_t>(*it);
        const int downstream = surface[at].downstream;
        if (wet[at] && downstream >= 0) wet[static_cast<std::size_t>(downstream)] = true;
    }
    for (const int index : order) {
        const auto at = static_cast<std::size_t>(index);
        if (!wet[at]) continue;
        auto& node = surface[at];
        if (node.downstream < 0) {
            node.level = bed[at] + 1;
        } else {
            const auto& below = surface[static_cast<std::size_t>(node.downstream)];
            const float local = std::clamp(hints[at].elevation, bed[at] + 4, bed[at] + 10);
            node.level = std::max(local, below.level);
        }
    }
    for (std::size_t at = 0; at < size; ++at) {
        if (!wet[at]) surface[at].level = std::min(surface[at].level, bed[at] - 1);
    }
    route_currents(surface, bed, stride);
    return surface;
}

std::array<Uv, 4> cell_uvs(const TerrainCell& cell, float inset) {
    // Which corner of the cell (a, b in 0..1, a along the columns) each field corner shows.
    // Field corners: (0,0) top-left, (1,0) top-right, (1,1) bottom-right, (0,1) bottom-left.
    constexpr int kCorners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const float size = 1.0f / kCellsPerTexture;
    const float lo = inset;
    const float hi = 1.0f - inset;
    std::array<Uv, 4> uvs{};
    for (int i = 0; i < 4; ++i) {
        const int cx = kCorners[i][0];
        const int cy = kCorners[i][1];
        int a = cx;
        int b = cy;
        switch (cell.rotation) {
        case 1: a = 1 - cy; b = cx; break;
        case 2: a = 1 - cx; b = 1 - cy; break;
        case 3: a = cy; b = 1 - cx; break;
        default: break;
        }
        uvs[static_cast<std::size_t>(i)] = Uv{(static_cast<float>(cell.column) + (a ? hi : lo)) * size,
                                              (static_cast<float>(cell.row) + (b ? hi : lo)) * size};
    }
    return uvs;
}

RgbaImage render_top_down(const Island& island, const GfxFile& felder, int tile) {
    if (tile < 1 || island.width < 1 || island.height < 1 ||
        tile > std::numeric_limits<int>::max() / std::max(island.width, island.height)) {
        throw FormatError("tile size is out of range");
    }
    RgbaImage image;
    image.width = island.width * tile;
    image.height = island.height * tile;
    image.pixels.assign(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height), Rgba{});

    // Decoded textures by id, on demand.
    std::map<std::uint16_t, RgbaImage> textures;
    std::map<std::uint32_t, std::size_t> index_of;
    for (std::size_t i = 0; i < felder.textures().size(); ++i) index_of[felder.textures()[i].id] = i;
    auto texture = [&](std::uint16_t id) -> const RgbaImage* {
        if (auto it = textures.find(id); it != textures.end()) return &it->second;
        const auto at = index_of.find(id);
        if (at == index_of.end()) return nullptr;
        return &textures.emplace(id, felder.decode_rgba(at->second)).first->second;
    };

    for (int ty = 0; ty < island.height; ++ty) {
        for (int tx = 0; tx < island.width; ++tx) {
            const TerrainCell cell = terrain_cell(island, tx, ty);
            if (!cell.valid) continue;
            const RgbaImage* source = texture(cell.texture);
            if (!source) continue;
            const auto uv = cell_uvs(cell);
            // Bilinear interpolation of the corner coordinates over the field (exact for a square).
            for (int y = 0; y < tile; ++y) {
                const float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(tile);
                for (int x = 0; x < tile; ++x) {
                    const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(tile);
                    const float top_u = uv[0].u + (uv[1].u - uv[0].u) * fx;
                    const float top_v = uv[0].v + (uv[1].v - uv[0].v) * fx;
                    const float bottom_u = uv[3].u + (uv[2].u - uv[3].u) * fx;
                    const float bottom_v = uv[3].v + (uv[2].v - uv[3].v) * fx;
                    const float u = top_u + (bottom_u - top_u) * fy;
                    const float v = top_v + (bottom_v - top_v) * fy;
                    const int sx = std::min(source->width - 1, static_cast<int>(u * static_cast<float>(source->width)));
                    const int sy = std::min(source->height - 1, static_cast<int>(v * static_cast<float>(source->height)));
                    const auto row = static_cast<std::size_t>(ty * tile + y) * static_cast<std::size_t>(image.width);
                    image.pixels[row + static_cast<std::size_t>(tx * tile + x)] =
                        source->pixels[static_cast<std::size_t>(sy * source->width + sx)];
                }
            }
        }
    }
    return image;
}

}  // namespace a1503::assets
