// SPDX-License-Identifier: GPL-3.0-or-later
// The map viewers' camera: world coordinates in fields, screen coordinates in pixels. In the
// isometric view (unturned) world x runs to the lower left and world y to the lower right, as the
// game's walls, roads and their corners show (see the README). No SDL, so the tests can check it.
#pragma once

#include <algorithm>
#include <array>
#include <limits>
#include <optional>

namespace a1503::app {

struct Point {
    float x = 0;
    float y = 0;
};

struct MinimapDiamond {
    std::array<Point, 4> corners;  // top, right, bottom, left

    Point project(Point uv) const {
        const bool right = uv.y >= uv.x;
        const auto top = corners[0], bottom = corners[2], side = corners[right ? 1 : 3];
        const float diagonal = std::min(uv.x, uv.y);
        const float edge = std::max(uv.x, uv.y) - diagonal;
        return {top.x + diagonal * (bottom.x - top.x) + edge * (side.x - top.x),
                top.y + diagonal * (bottom.y - top.y) + edge * (side.y - top.y)};
    }

    std::optional<Point> unproject(Point at, bool clamp_to_edge = false) const {
        const auto top = corners[0], bottom = corners[2];
        const Point p{at.x - top.x, at.y - top.y};
        const Point d{bottom.x - top.x, bottom.y - top.y};
        for (const std::size_t side : {1u, 3u}) {
            const Point e{corners[side].x - top.x, corners[side].y - top.y};
            const float det = d.x * e.y - d.y * e.x;
            if (det == 0) continue;
            const float diagonal = (p.x * e.y - p.y * e.x) / det;
            const float edge = (d.x * p.y - d.y * p.x) / det;
            if (diagonal >= 0 && edge >= 0 && diagonal + edge <= 1) {
                return side == 1 ? Point{diagonal, diagonal + edge} : Point{diagonal + edge, diagonal};
            }
        }
        constexpr std::array<Point, 4> uv{{{0, 0}, {0, 1}, {1, 1}, {1, 0}}};
        float best = std::numeric_limits<float>::infinity();
        Point nearest;
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const std::size_t next = (i + 1) % corners.size();
            const auto a = corners[i], b = corners[next];
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float length_squared = dx * dx + dy * dy;
            if (length_squared == 0) continue;
            const float t = std::clamp(((at.x - a.x) * dx + (at.y - a.y) * dy) / length_squared, 0.0f, 1.0f);
            const float sx = at.x - (a.x + dx * t), sy = at.y - (a.y + dy * t);
            const float distance = sx * sx + sy * sy;
            if (distance >= best) continue;
            best = distance;
            nearest = {uv[i].x + (uv[next].x - uv[i].x) * t, uv[i].y + (uv[next].y - uv[i].y) * t};
        }
        if (best <= 1.0f || (clamp_to_edge && best < std::numeric_limits<float>::infinity())) return nearest;
        return std::nullopt;
    }
};

inline Point edge_scroll_vector(Point mouse, float width, float height, float margin) {
    if (margin <= 0 || mouse.x < 0 || mouse.y < 0 || mouse.x >= width || mouse.y >= height) return {};
    const auto axis = [margin](float at, float size) {
        const float band = std::min(margin, size / 2);
        return std::max(0.0f, (at - (size - band)) / band) - std::max(0.0f, (band - at) / band);
    };
    return {axis(mouse.x, width), axis(mouse.y, height)};
}

struct Camera {
    static constexpr float kMinZoom = 0.25f;  // a whole 1024x1024 world fits a window
    static constexpr float kMaxZoom = 256.0f;

    struct ZoomRange {
        float min, max;
        float clamp(float value) const { return std::clamp(value, min, max); }
    };
    static constexpr ZoomRange kViewerZoom{kMinZoom, kMaxZoom};
    // Below this zoom the overview substitutes cached islands and a flat sea colour.
    static constexpr float kDetailedTerrainZoom = 6.0f;
    static constexpr ZoomRange kGameZoom{kDetailedTerrainZoom, 52.9f};

    bool isometric = true;
    int rotation = 0;        // quarter turns of the view, clockwise on the screen (0..3)
    float zoom = 16;         // isometric: a field is 2*zoom wide and zoom high; top-down: zoom wide
    Point center{0, 0};      // world point in the middle of the screen
    float width = 1;         // screen size in pixels
    float height = 1;

    // A world offset in screen axes: (a, b) with a running to the lower right and b to the lower left
    // (unturned isometric view), i.e. (y, x). Each quarter turn of the view then takes (a, b) to
    // (-b, a): what lay to the lower right comes to lie to the lower left.
    static Point turn(Point d, int quarters) {
        for (int i = 0; i < (quarters & 3); ++i) d = Point{-d.y, d.x};
        return d;
    }
    static Point to_view(float wx, float wy, int quarters) { return turn(Point{wy, wx}, quarters); }
    static Point from_view(Point t, int quarters) {
        const Point d = turn(t, 4 - (quarters & 3));
        return Point{d.y, d.x};
    }

    // How far back (small) or front (large) a world point lies in this view.
    float depth(float wx, float wy) const {
        const Point t = to_view(wx, wy, rotation);
        return t.x + t.y;
    }

    // World offset -> screen offset, ground level (height 0).
    Point project(float wx, float wy) const {
        const Point t = to_view(wx, wy, rotation);
        if (!isometric) return {t.x * zoom, t.y * zoom};
        return {(t.x - t.y) * zoom, (t.x + t.y) * zoom * 0.5f};
    }

    Point unproject(float sx, float sy) const {
        Point t;
        if (!isometric) {
            t = {sx / zoom, sy / zoom};
        } else {
            const float a = sx / zoom;          // x - y, turned
            const float b = sy / (zoom * 0.5f); // x + y, turned
            t = {(a + b) / 2, (b - a) / 2};
        }
        return from_view(t, rotation);
    }

    // `lift`: how far the point is raised, in units of `zoom` pixels (a field is 2 units wide in the
    // isometric view). Only the isometric view shows it; seen from above nothing is raised.
    Point to_screen(float wx, float wy, float lift = 0) const {
        const Point p = project(wx - center.x, wy - center.y);
        return {p.x + width / 2, p.y + height / 2 - (isometric ? lift * zoom : 0)};
    }

    // The ground point (height 0) under a screen point.
    Point to_world(float sx, float sy) const {
        const Point w = unproject(sx - width / 2, sy - height / 2);
        return {w.x + center.x, w.y + center.y};
    }

    // Zooms by `factor` keeping the ground point under (sx, sy) where it is.
    void zoom_at(float factor, float sx, float sy, ZoomRange range = kViewerZoom) {
        const float next = range.clamp(zoom * factor);
        if (next == zoom) return;
        const Point before = to_world(sx, sy);
        zoom = next;
        const Point after = to_world(sx, sy);
        center.x += before.x - after.x;
        center.y += before.y - after.y;
    }

    // Moves the picture by (dx, dy) screen pixels.
    void pan(float dx, float dy) {
        const Point d = unproject(dx, dy);
        center.x -= d.x;
        center.y -= d.y;
    }
};

}  // namespace a1503::app
