// SPDX-License-Identifier: GPL-3.0-or-later
#include "gallery.hpp"

#include "a1503/assets/gfx_file.hpp"
#include "a1503/assets/inc_file.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace a1503::app {

namespace fs = std::filesystem;
using assets::GfxFile;
using assets::RgbaImage;

namespace {

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Area average down to `max_side` pixels on the longer side, colours weighted by their opacity.
RgbaImage shrink(const RgbaImage& source, int max_side) {
    if (source.width <= max_side && source.height <= max_side) return source;
    const double factor = static_cast<double>(std::max(source.width, source.height)) / max_side;
    RgbaImage out;
    out.width = std::max(1, static_cast<int>(std::lround(source.width / factor)));
    out.height = std::max(1, static_cast<int>(std::lround(source.height / factor)));
    out.pixels.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
    for (int y = 0; y < out.height; ++y) {
        const int y0 = y * source.height / out.height;
        const int y1 = std::max(y0 + 1, (y + 1) * source.height / out.height);
        for (int x = 0; x < out.width; ++x) {
            const int x0 = x * source.width / out.width;
            const int x1 = std::max(x0 + 1, (x + 1) * source.width / out.width);
            std::uint64_t r = 0, g = 0, b = 0, a = 0, count = 0;
            for (int sy = y0; sy < y1; ++sy) {
                for (int sx = x0; sx < x1; ++sx) {
                    const auto& p = source.pixels[static_cast<std::size_t>(sy) * static_cast<std::size_t>(source.width) +
                                                  static_cast<std::size_t>(sx)];
                    r += static_cast<std::uint64_t>(p.r) * p.a;
                    g += static_cast<std::uint64_t>(p.g) * p.a;
                    b += static_cast<std::uint64_t>(p.b) * p.a;
                    a += p.a;
                    ++count;
                }
            }
            auto& q = out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)];
            q.a = static_cast<std::uint8_t>(a / count);
            if (a > 0) {
                q.r = static_cast<std::uint8_t>(r / a);
                q.g = static_cast<std::uint8_t>(g / a);
                q.b = static_cast<std::uint8_t>(b / a);
            }
        }
    }
    return out;
}

bool inside(const SDL_FRect& rect, float x, float y) {
    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

void fill(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(renderer, &rect);
}

void outline(SDL_Renderer* renderer, const SDL_FRect& rect, SDL_Color color, float width) {
    fill(renderer, {rect.x, rect.y, rect.w, width}, color);
    fill(renderer, {rect.x, rect.y + rect.h - width, rect.w, width}, color);
    fill(renderer, {rect.x, rect.y, width, rect.h}, color);
    fill(renderer, {rect.x + rect.w - width, rect.y, width, rect.h}, color);
}

void checkerboard(SDL_Renderer* renderer, const SDL_FRect& area, float cell) {
    std::vector<SDL_FRect> dark;
    for (float y = 0; y < area.h; y += cell) {
        for (float x = 0; x < area.w; x += cell) {
            const auto cx = static_cast<long>(x / cell);
            const auto cy = static_cast<long>(y / cell);
            if ((cx + cy) % 2 == 0) {
                dark.push_back(SDL_FRect{area.x + x, area.y + y, std::min(cell, area.w - x), std::min(cell, area.h - y)});
            }
        }
    }
    SDL_SetRenderDrawColor(renderer, 70, 70, 70, 255);
    SDL_RenderFillRect(renderer, &area);
    SDL_SetRenderDrawColor(renderer, 95, 95, 95, 255);
    SDL_RenderFillRects(renderer, dark.data(), static_cast<int>(dark.size()));
}

// A vertical scroll bar at the right edge of `area` when not everything fits.
void scroll_bar(SDL_Renderer* renderer, const SDL_FRect& area, long first, long shown, long total, float width) {
    if (total <= shown || total <= 0) return;
    const SDL_FRect track{area.x + area.w - width, area.y, width, area.h};
    fill(renderer, track, SDL_Color{50, 47, 43, 255});
    const float h = std::max(width * 2, area.h * static_cast<float>(shown) / static_cast<float>(total));
    const float y = area.y + (area.h - h) * static_cast<float>(first) / static_cast<float>(total - shown);
    fill(renderer, SDL_FRect{track.x, y, width, h}, kGrey);
}

constexpr SDL_Color kPanel{44, 41, 37, 255};
constexpr SDL_Color kHighlight{90, 72, 38, 255};

}  // namespace

struct GraphicsGallery::Impl {
    enum class Mode { Grid, Detail };
    enum class Thumb : std::uint8_t { Missing, Ready, Failed };

    // Positions in render pixels, worked out from the window size for each event and frame.
    struct Layout {
        float ui = 2;
        float line = 0;
        SDL_FRect list{};    // the file list, below its filter row
        SDL_FRect filter{};  // the filter row
        SDL_FRect grid{};
        float thumb = 0;     // the thumbnail square
        float cell_w = 0;
        float cell_h = 0;
        long columns = 1;
        long rows_shown = 1;
        long list_rows = 1;
    };

    SDL_Renderer* renderer;
    SDL_Window* window;
    fs::path game_folder;

    std::vector<fs::path> files;
    std::vector<std::size_t> shown;  // indices into `files` that pass the filter
    std::string filter;
    long list_top = 0;

    std::size_t file = 0;
    bool file_loaded = false;
    std::unique_ptr<GfxFile> gfx;
    std::map<std::uint32_t, std::string> names;
    std::string file_error;

    std::vector<TexturePtr> thumbs;
    std::vector<Thumb> thumb_state;
    std::size_t selected = 0;
    std::optional<std::size_t> hovered;
    long grid_top = 0;
    float wheel = 0;

    Mode mode = Mode::Grid;
    TexturePtr large;
    std::string large_error;

    float mouse_x = -1;
    float mouse_y = -1;

    Impl(SDL_Renderer* r, SDL_Window* w, const fs::path& folder) : renderer(r), window(w), game_folder(folder) {
        for (const char* sub : {"ToolGfx", "Textures"}) {
            std::error_code ec;
            for (fs::directory_iterator it(game_folder / sub, ec), end; !ec && it != end; it.increment(ec)) {
                if (it->is_regular_file() && lower(it->path().extension().string()) == ".tex") {
                    files.push_back(fs::relative(it->path(), game_folder, ec));
                }
            }
        }
        std::sort(files.begin(), files.end(),
                  [](const fs::path& a, const fs::path& b) { return lower(a.generic_string()) < lower(b.generic_string()); });
        apply_filter();
        SDL_Log("Graphics gallery: %zu .tex files", files.size());
    }

    std::size_t texture_count() const { return gfx ? gfx->textures().size() : 0; }

    Layout layout() const {
        int width = 0;
        int height = 0;
        SDL_GetRenderOutputSize(renderer, &width, &height);
        Layout l;
        l.ui = ui_scale(window);
        l.line = kGlyph * l.ui + 6;
        const float top = 8 + l.line * 3 + 6;
        const float w = static_cast<float>(width);
        const float h = static_cast<float>(height);
        const float list_w = std::clamp(w * 0.28f, 160.0f, 40 * kGlyph * l.ui);
        l.filter = SDL_FRect{10, top, list_w, l.line + 4};
        l.list = SDL_FRect{10, top + l.filter.h + 4, list_w, std::max(l.line, h - top - l.filter.h - 14)};
        l.list_rows = std::max(1L, static_cast<long>(l.list.h / l.line));
        const float grid_x = l.list.x + l.list.w + 16;
        l.grid = SDL_FRect{grid_x, top, std::max(l.line, w - grid_x - 10), std::max(l.line, h - top - 10)};
        l.thumb = 56 * l.ui;
        l.cell_w = l.thumb + 14;
        l.cell_h = l.thumb + l.line + 14;
        l.columns = std::max(1L, static_cast<long>((l.grid.w - 10) / l.cell_w));
        l.rows_shown = std::max(1L, static_cast<long>(l.grid.h / l.cell_h));
        return l;
    }

    SDL_FRect cell_rect(const Layout& l, std::size_t index) const {
        const long i = static_cast<long>(index);
        const long row = i / l.columns - grid_top;
        const long column = i % l.columns;
        return SDL_FRect{l.grid.x + static_cast<float>(column) * l.cell_w, l.grid.y + static_cast<float>(row) * l.cell_h,
                         l.cell_w - 6, l.cell_h - 6};
    }

    std::optional<std::size_t> cell_at(const Layout& l, float x, float y) const {
        if (!inside(l.grid, x, y)) return std::nullopt;
        const long column = static_cast<long>((x - l.grid.x) / l.cell_w);
        const long row = static_cast<long>((y - l.grid.y) / l.cell_h);
        if (column >= l.columns || row >= l.rows_shown) return std::nullopt;
        const long index = (grid_top + row) * l.columns + column;
        if (index < 0 || static_cast<std::size_t>(index) >= texture_count()) return std::nullopt;
        if (!inside(cell_rect(l, static_cast<std::size_t>(index)), x, y)) return std::nullopt;
        return static_cast<std::size_t>(index);
    }

    void apply_filter() {
        shown.clear();
        const std::string wanted = lower(filter);
        for (std::size_t i = 0; i < files.size(); ++i) {
            if (wanted.empty() || lower(files[i].generic_string()).find(wanted) != std::string::npos) shown.push_back(i);
        }
        list_top = 0;
        reveal_file(layout());
    }

    void reveal_file(const Layout& l) {
        const auto it = std::find(shown.begin(), shown.end(), file);
        if (it != shown.end()) {
            const long row = static_cast<long>(it - shown.begin());
            if (row < list_top) list_top = row;
            if (row >= list_top + l.list_rows) list_top = row - l.list_rows + 1;
        }
        clamp_list(l);
    }

    void clamp_list(const Layout& l) {
        list_top = std::clamp(list_top, 0L, std::max(0L, static_cast<long>(shown.size()) - l.list_rows));
    }

    void clamp_grid(const Layout& l) {
        const long rows = (static_cast<long>(texture_count()) + l.columns - 1) / l.columns;
        grid_top = std::clamp(grid_top, 0L, std::max(0L, rows - l.rows_shown));
    }

    void reveal_selected(const Layout& l) {
        const long row = static_cast<long>(selected) / l.columns;
        if (row < grid_top) grid_top = row;
        if (row >= grid_top + l.rows_shown) grid_top = row - l.rows_shown + 1;
        clamp_grid(l);
    }

    void open_file(std::size_t index) {
        file = index;
        file_loaded = true;
        gfx.reset();
        names.clear();
        thumbs.clear();
        thumb_state.clear();
        file_error.clear();
        selected = 0;
        hovered.reset();
        grid_top = 0;
        large.reset();
        const auto path = game_folder / files[index];
        try {
            gfx = std::make_unique<GfxFile>(GfxFile::load(path));
        } catch (const std::exception& error) {
            file_error = error.what();
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", error.what());
            mode = Mode::Grid;
            return;
        }
        try {
            auto inc = path;
            inc.replace_extension(".inc");
            for (const auto& entry : assets::load_inc(inc)) names[entry.texture_id] = entry.name;
        } catch (const std::exception&) {
            // The names are optional.
        }
        thumbs.resize(texture_count());
        thumb_state.assign(texture_count(), Thumb::Missing);
        if (mode == Mode::Detail) show_large(0);
    }

    void step_file(int delta) {
        if (shown.empty()) return;
        const auto it = std::find(shown.begin(), shown.end(), file);
        const long count = static_cast<long>(shown.size());
        long position = it == shown.end() ? (delta > 0 ? -1 : 0) : static_cast<long>(it - shown.begin());
        position = ((position + delta) % count + count) % count;
        open_file(shown[static_cast<std::size_t>(position)]);
        reveal_file(layout());
    }

    std::string texture_info(std::size_t index) const {
        if (!gfx || index >= texture_count()) return {};
        const auto& ref = gfx->textures()[index];
        const auto& h = ref.header;
        const auto name = names.find(ref.id);
        return "texture " + std::to_string(index + 1) + "/" + std::to_string(texture_count()) + "  id " +
               std::to_string(ref.id) + (name != names.end() ? " (" + name->second + ")" : "") + "  " +
               std::to_string(h.width) + "x" + std::to_string(h.height) + "  " + h.format_name + "  palette " +
               std::to_string(h.palette);
    }

    void show_large(std::size_t index) {
        large.reset();
        large_error.clear();
        if (index >= texture_count()) return;
        selected = index;
        try {
            large = make_texture(renderer, gfx->decode_rgba(index));
        } catch (const std::exception& error) {
            large_error = error.what();
        }
    }

    void step_large(long delta) {
        const long count = static_cast<long>(texture_count());
        if (count == 0) return;
        show_large(static_cast<std::size_t>(((static_cast<long>(selected) + delta) % count + count) % count));
    }

    void make_thumb(std::size_t index, int side) {
        try {
            const auto image = shrink(gfx->decode_rgba(index), side);
            const bool small = image.width <= side / 2 && image.height <= side / 2;
            thumbs[index] = make_texture(renderer, image, small ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
            thumb_state[index] = thumbs[index] ? Thumb::Ready : Thumb::Failed;
        } catch (const std::exception&) {
            thumb_state[index] = Thumb::Failed;
        }
    }

    Screen leave() {
        SDL_StopTextInput(window);
        return Screen::Menu;
    }

    Screen handle(const SDL_Event& event) {
        const Layout l = layout();
        if (event.type == SDL_EVENT_MOUSE_MOTION) {
            mouse_x = event.motion.x;
            mouse_y = event.motion.y;
            return Screen::Viewer;
        }
        if (mode == Mode::Detail) return handle_detail(event);

        switch (event.type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            wheel += event.wheel.y;
            const long steps = static_cast<long>(wheel);
            if (steps == 0) break;
            wheel -= static_cast<float>(steps);
            if (inside(l.list, mouse_x, mouse_y) || inside(l.filter, mouse_x, mouse_y)) {
                list_top -= steps * 3;
                clamp_list(l);
            } else {
                grid_top -= steps;
                clamp_grid(l);
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event.button.button != SDL_BUTTON_LEFT) break;
            if (inside(l.list, event.button.x, event.button.y)) {
                const long row = list_top + static_cast<long>((event.button.y - l.list.y) / l.line);
                if (row >= 0 && row < static_cast<long>(shown.size())) {
                    open_file(shown[static_cast<std::size_t>(row)]);
                }
            } else if (const auto cell = cell_at(l, event.button.x, event.button.y)) {
                mode = Mode::Detail;
                show_large(*cell);
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (event.text.text && *event.text.text) {
                filter += event.text.text;
                apply_filter();
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            switch (event.key.key) {
            case SDLK_ESCAPE: return leave();
            case SDLK_BACKSPACE:
                if (!filter.empty()) {
                    // Drop one UTF-8 character.
                    do filter.pop_back();
                    while (!filter.empty() && (static_cast<unsigned char>(filter.back()) & 0xC0) == 0x80);
                    apply_filter();
                }
                break;
            case SDLK_LEFT: move_selection(l, -1); break;
            case SDLK_RIGHT: move_selection(l, 1); break;
            case SDLK_UP: move_selection(l, -l.columns); break;
            case SDLK_DOWN: move_selection(l, l.columns); break;
            case SDLK_HOME: move_selection(l, -static_cast<long>(texture_count())); break;
            case SDLK_END: move_selection(l, static_cast<long>(texture_count())); break;
            case SDLK_PAGEUP: step_file(-1); break;
            case SDLK_PAGEDOWN: step_file(1); break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                if (texture_count() > 0) {
                    mode = Mode::Detail;
                    show_large(selected);
                }
                break;
            default: break;
            }
            break;
        default: break;
        }
        return Screen::Viewer;
    }

    void move_selection(const Layout& l, long delta) {
        const long count = static_cast<long>(texture_count());
        if (count == 0) return;
        selected = static_cast<std::size_t>(std::clamp(static_cast<long>(selected) + delta, 0L, count - 1));
        reveal_selected(l);
    }

    Screen handle_detail(const SDL_Event& event) {
        if (event.type == SDL_EVENT_MOUSE_WHEEL) {
            wheel += event.wheel.y;
            const long steps = static_cast<long>(wheel);
            wheel -= static_cast<float>(steps);
            if (steps != 0) step_large(-steps);
        } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            back_to_grid();
        } else if (event.type == SDL_EVENT_KEY_DOWN) {
            switch (event.key.key) {
            case SDLK_ESCAPE:
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_BACKSPACE: back_to_grid(); break;
            case SDLK_LEFT: step_large(-1); break;
            case SDLK_RIGHT: step_large(1); break;
            case SDLK_PAGEUP: step_large(-10); break;
            case SDLK_PAGEDOWN: step_large(10); break;
            case SDLK_HOME: show_large(0); break;
            case SDLK_END:
                if (texture_count() > 0) show_large(texture_count() - 1);
                break;
            case SDLK_UP: step_file(-1); break;
            case SDLK_DOWN: step_file(1); break;
            default: break;
            }
        }
        return Screen::Viewer;
    }

    void back_to_grid() {
        mode = Mode::Grid;
        large.reset();
        reveal_selected(layout());
    }

    std::string title() const {
        if (files.empty()) return "no .tex files found";
        std::string text = "[" + std::to_string(file + 1) + "/" + std::to_string(files.size()) + "] " + files[file].generic_string();
        if (gfx) text += "  -  " + std::to_string(texture_count()) + (texture_count() == 1 ? " texture" : " textures");
        return text;
    }

    void draw() {
        int width = 0;
        int height = 0;
        SDL_GetRenderOutputSize(renderer, &width, &height);
        const Layout l = layout();
        SDL_SetRenderDrawColor(renderer, 32, 30, 28, 255);
        SDL_RenderClear(renderer);
        if (mode == Mode::Detail) {
            draw_detail(l, static_cast<float>(width), static_cast<float>(height));
        } else {
            draw_grid(l);
        }
    }

    void draw_detail(const Layout& l, float width, float height) {
        const float top = 8 + l.line * 3 + 6;
        if (large) {
            const float tw = static_cast<float>(large->w);
            const float th = static_cast<float>(large->h);
            const float avail_w = width - 20;
            const float avail_h = height - top - 10;
            float zoom = std::min(avail_w / tw, avail_h / th);
            zoom = zoom >= 1 ? std::min(std::floor(zoom), 8.0f) : zoom;
            const SDL_FRect dst{std::round((width - tw * zoom) / 2), std::round(top + (avail_h - th * zoom) / 2), tw * zoom, th * zoom};
            checkerboard(renderer, dst, 8 * l.ui);
            SDL_RenderTexture(renderer, large.get(), nullptr, &dst);
        }
        draw_text(renderer, 10, 8, l.ui, kGold, fit_text(title(), width - 20, l.ui));
        const std::string info = large_error.empty() ? texture_info(selected) : texture_info(selected) + "  ERROR: " + large_error;
        draw_text(renderer, 10, 8 + l.line, l.ui, large_error.empty() ? kWhite : kRed, fit_text(info, width - 20, l.ui));
        draw_text(renderer, 10, 8 + l.line * 2, l.ui, kGrey,
                  fit_text("Left/Right texture  PgUp/PgDn +-10  Up/Down file  Esc or click: back to the gallery", width - 20, l.ui));
    }

    void draw_grid(const Layout& l) {
        const float full_w = l.grid.x + l.grid.w - 10;
        hovered = cell_at(l, mouse_x, mouse_y);

        // Header: file, the texture under the mouse (or the selected one), keys.
        draw_text(renderer, 10, 8, l.ui, kGold, fit_text(title(), full_w, l.ui));
        if (!file_error.empty()) {
            draw_text(renderer, 10, 8 + l.line, l.ui, kRed, fit_text(file_error, full_w, l.ui));
        } else {
            draw_text(renderer, 10, 8 + l.line, l.ui, kWhite, fit_text(texture_info(hovered.value_or(selected)), full_w, l.ui));
        }
        draw_text(renderer, 10, 8 + l.line * 2, l.ui, kGrey,
                  fit_text("Click or Enter: enlarge  Arrows: select  PgUp/PgDn: file  Type: filter files  Esc: menu", full_w, l.ui));

        // The filter and the file list.
        fill(renderer, l.filter, kPanel);
        const std::string filter_text = filter.empty() ? "Type to filter files" : "Filter: " + filter + "_";
        draw_text(renderer, l.filter.x + 6, l.filter.y + 5, l.ui, filter.empty() ? kGrey : kWhite,
                  fit_text(filter_text + "  (" + std::to_string(shown.size()) + ")", l.filter.w - 12, l.ui));
        fill(renderer, l.list, kPanel);
        const float bar = 3 * l.ui;
        for (long row = 0; row < l.list_rows; ++row) {
            const long position = list_top + row;
            if (position >= static_cast<long>(shown.size())) break;
            const std::size_t index = shown[static_cast<std::size_t>(position)];
            const SDL_FRect rect{l.list.x, l.list.y + static_cast<float>(row) * l.line, l.list.w - bar - 2, l.line};
            const bool current = file_loaded && index == file;
            if (current) fill(renderer, rect, kHighlight);
            else if (inside(rect, mouse_x, mouse_y)) fill(renderer, rect, SDL_Color{60, 56, 50, 255});
            std::string label = files[index].generic_string();
            if (label.size() > 4) label.resize(label.size() - 4);  // without ".tex"
            draw_text(renderer, rect.x + 6, rect.y + 3, l.ui, current ? kGold : kWhite, fit_text(label, rect.w - 12, l.ui));
        }
        scroll_bar(renderer, l.list, list_top, l.list_rows, static_cast<long>(shown.size()), bar);

        // The thumbnails. Missing ones are decoded for a few milliseconds per frame.
        const std::size_t count = texture_count();
        const int side = static_cast<int>(l.thumb);
        const Uint64 deadline = SDL_GetTicksNS() + 8'000'000;
        for (long row = 0; row < l.rows_shown; ++row) {
            for (long column = 0; column < l.columns; ++column) {
                const long i = (grid_top + row) * l.columns + column;
                if (i < 0 || static_cast<std::size_t>(i) >= count) break;
                const auto index = static_cast<std::size_t>(i);
                const SDL_FRect cell = cell_rect(l, index);
                const bool is_selected = index == selected;
                fill(renderer, cell, is_selected ? kHighlight : kPanel);
                const SDL_FRect square{cell.x + 4, cell.y + 4, l.thumb, l.thumb};
                if (thumb_state[index] == Thumb::Missing && SDL_GetTicksNS() < deadline) make_thumb(index, side);
                if (thumb_state[index] == Thumb::Ready) {
                    const float tw = static_cast<float>(thumbs[index]->w);
                    const float th = static_cast<float>(thumbs[index]->h);
                    float zoom = std::min(l.thumb / tw, l.thumb / th);
                    zoom = zoom >= 1 ? std::min(std::floor(zoom), 4.0f) : zoom;
                    const SDL_FRect dst{std::round(square.x + (l.thumb - tw * zoom) / 2),
                                        std::round(square.y + (l.thumb - th * zoom) / 2), tw * zoom, th * zoom};
                    checkerboard(renderer, dst, 4 * l.ui);
                    SDL_RenderTexture(renderer, thumbs[index].get(), nullptr, &dst);
                } else if (thumb_state[index] == Thumb::Failed) {
                    draw_text(renderer, square.x + 4, square.y + l.thumb / 2 - kGlyph * l.ui / 2, l.ui, kRed, "error");
                }
                const auto& h = gfx->textures()[index].header;
                const std::string caption = std::to_string(index + 1) + "  " + std::to_string(h.width) + "x" + std::to_string(h.height);
                draw_text(renderer, cell.x + 4, cell.y + l.thumb + 8, l.ui, is_selected ? kGold : kGrey,
                          fit_text(caption, cell.w - 8, l.ui));
                if (hovered && *hovered == index) outline(renderer, cell, kGold, std::max(1.0f, l.ui / 2));
            }
        }
        const long rows = (static_cast<long>(count) + l.columns - 1) / l.columns;
        scroll_bar(renderer, l.grid, grid_top, l.rows_shown, rows, bar);
        if (count == 0 && file_error.empty() && gfx) {
            draw_text(renderer, l.grid.x, l.grid.y, l.ui, kGrey, "no textures in this file");
        }
    }
};

GraphicsGallery::GraphicsGallery(SDL_Renderer* renderer, SDL_Window* window, const fs::path& game_folder)
    : impl_(std::make_unique<Impl>(renderer, window, game_folder)) {}

GraphicsGallery::~GraphicsGallery() = default;

void GraphicsGallery::enter(const std::string& start_file) {
    auto& g = *impl_;
    SDL_SetRenderLogicalPresentation(g.renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_StartTextInput(g.window);
    g.mode = Impl::Mode::Grid;
    g.large.reset();
    if (g.files.empty()) return;
    std::size_t index = g.file;
    const std::string wanted = lower(fs::path(start_file.empty() ? "ToolGfx/Startup.tex" : start_file).generic_string());
    if (!start_file.empty() || !g.file_loaded) {
        for (std::size_t i = 0; i < g.files.size(); ++i) {
            if (lower(g.files[i].generic_string()) == wanted) index = i;
        }
    }
    if (!g.file_loaded || index != g.file) g.open_file(index);
    g.reveal_file(g.layout());
}

Screen GraphicsGallery::handle(const SDL_Event& event) { return impl_->handle(event); }

void GraphicsGallery::draw() { impl_->draw(); }

}  // namespace a1503::app
