// SPDX-License-Identifier: GPL-3.0-or-later
#include "draw.hpp"

#include "o1503/assets/font_file.hpp"
#include "o1503/assets/text_file.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace o1503::app {

TexturePtr make_texture(SDL_Renderer* renderer, const assets::RgbaImage& image, SDL_ScaleMode scale_mode) {
    if (image.width <= 0 || image.height <= 0) return nullptr;
    TexturePtr texture(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image.width, image.height));
    if (!texture) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "texture %dx%d: %s", image.width, image.height, SDL_GetError());
        return nullptr;
    }
    SDL_UpdateTexture(texture.get(), nullptr, image.pixels.data(), image.width * 4);
    SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture.get(), scale_mode);
    return texture;
}

namespace {

// SDL's debug font has ASCII only: other letters of Western European names are spelt in ASCII
// ("Bärentatze" as "Baerentatze", "Gefährte" as "Gefaehrte", "José" as "Jose").
std::string ascii_spelling(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out += static_cast<char>(c);
            continue;
        }
        if (c == 0xC3 && i + 1 < text.size()) {
            const auto d = static_cast<unsigned char>(text[i + 1]) + 0x40;  // the Latin-1 code point
            ++i;
            static const char* const spelt[64] = {
                "A", "A", "A", "A", "Ae", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
                "D", "N", "O", "O", "O", "O", "Oe", "x", "O", "U", "U", "U", "Ue", "Y", "Th", "ss",
                "a", "a", "a", "a", "ae", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
                "d", "n", "o", "o", "o", "o", "oe", ":", "o", "u", "u", "u", "ue", "y", "th", "y",
            };
            out += d >= 0xC0 && d <= 0xFF ? spelt[d - 0xC0] : "?";
            continue;
        }
        // Another code point: one '?' for its lead byte, none for its continuation bytes.
        if ((c & 0xC0) != 0x80) out += '?';
    }
    return out;
}

}  // namespace

namespace {

// A game font in one texture: white letters (to be tinted), black outline, a half-transparent shadow.
struct LoadedFont {
    assets::Font font;
    TexturePtr texture;
    std::array<SDL_FRect, 256> rects{};  // in the texture
    int texture_w = 0;
    int texture_h = 0;
    float cap() const { return static_cast<float>(std::max(1, font.baseline - font.cap_top)); }
};
std::vector<LoadedFont> g_fonts;  // smallest first

LoadedFont make_font(SDL_Renderer* renderer, assets::Font font) {
    LoadedFont out;
    int width = 1;
    for (const auto& g : font.glyphs) width += g.width + 1;
    assets::RgbaImage image;
    image.width = width;
    image.height = font.height;
    image.pixels.assign(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height), assets::Rgba{});
    int x0 = 1;
    for (std::size_t code = 0; code < 256; ++code) {
        const auto& g = font.glyphs[code];
        if (g.width <= 0) continue;
        for (int y = 0; y < font.height; ++y) {
            for (int x = 0; x < g.width; ++x) {
                const auto v = g.pixels[static_cast<std::size_t>(y * g.width + x)];
                auto& p = image.pixels[static_cast<std::size_t>(y * image.width + x0 + x)];
                if (v == assets::kFontLetter) p = assets::Rgba{255, 255, 255, 255};
                if (v == assets::kFontOutline) p = assets::Rgba{0, 0, 0, 255};
                if (v == assets::kFontShadow) p = assets::Rgba{0, 0, 0, 110};
            }
        }
        out.rects[code] = SDL_FRect{static_cast<float>(x0), 0, static_cast<float>(g.width), static_cast<float>(font.height)};
        x0 += g.width + 1;
    }
    out.texture = make_texture(renderer, image, SDL_SCALEMODE_NEAREST);
    out.texture_w = image.width;
    out.texture_h = image.height;
    out.font = std::move(font);
    return out;
}

// The font for capitals `cap` pixels high, and how much to scale it: 1 when it is near enough.
std::pair<const LoadedFont*, float> pick_font(float cap) {
    const LoadedFont* best = nullptr;
    float best_error = 0;
    for (const auto& f : g_fonts) {
        const float error = std::abs(std::log(f.cap() / cap));
        if (!best || error < best_error) {
            best = &f;
            best_error = error;
        }
    }
    if (!best) return {nullptr, 1};
    const float ratio = cap / best->cap();
    return {best, ratio > 0.7f && ratio < 1.45f ? 1.0f : ratio};
}

void draw_game_text(SDL_Renderer* renderer, const LoadedFont& f, float scale, float x, float y, SDL_Color color,
                    const std::string& codes) {
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    const SDL_FColor tint{color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f};
    // Whole pixels at 1:1, so the font stays sharp.
    float pen = scale == 1.0f ? std::round(x) : x;
    const float top = (scale == 1.0f ? std::round(y) : y) - static_cast<float>(f.font.cap_top) * scale;
    for (const char ch : codes) {
        const auto code = static_cast<unsigned char>(ch);
        const auto& g = f.font.glyphs[code];
        if (g.advance <= 0) continue;
        const SDL_FRect& r = f.rects[code];
        const float u0 = r.x / static_cast<float>(f.texture_w);
        const float u1 = (r.x + r.w) / static_cast<float>(f.texture_w);
        const float x1 = pen + r.w * scale;
        const float y1 = top + r.h * scale;
        const auto base = static_cast<int>(vertices.size());
        vertices.push_back(SDL_Vertex{{pen, top}, tint, {u0, 0}});
        vertices.push_back(SDL_Vertex{{x1, top}, tint, {u1, 0}});
        vertices.push_back(SDL_Vertex{{x1, y1}, tint, {u1, 1}});
        vertices.push_back(SDL_Vertex{{pen, y1}, tint, {u0, 1}});
        for (const int k : {0, 1, 2, 0, 2, 3}) indices.push_back(base + k);
        pen += static_cast<float>(g.advance) * scale;
    }
    if (vertices.empty()) return;
    SDL_SetTextureScaleMode(f.texture.get(), scale == 1.0f ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    SDL_RenderGeometry(renderer, f.texture.get(), vertices.data(), static_cast<int>(vertices.size()), indices.data(),
                       static_cast<int>(indices.size()));
}

}  // namespace

void load_fonts(SDL_Renderer* renderer, const std::filesystem::path& game_folder) {
    g_fonts.clear();
    for (const char* name : {"MainSmall.zei", "MainMedium.zei", "MainLarge.zei"}) {
        try {
            auto loaded = make_font(renderer, assets::load_font(game_folder / "ToolGfx" / name));
            if (loaded.texture) g_fonts.push_back(std::move(loaded));
        } catch (const std::exception& error) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "font %s: %s", name, error.what());
        }
    }
    std::sort(g_fonts.begin(), g_fonts.end(), [](const LoadedFont& a, const LoadedFont& b) { return a.cap() < b.cap(); });
    SDL_Log("Fonts: %zu of the game's (capitals %s pixels high)", g_fonts.size(), [] {
        std::string caps;
        for (const auto& f : g_fonts) caps += (caps.empty() ? "" : ", ") + std::to_string(static_cast<int>(f.cap()));
        return caps.empty() ? std::string("none") : caps;
    }().c_str());
}

void unload_fonts() { g_fonts.clear(); }

bool fonts_loaded() { return !g_fonts.empty(); }

void draw_text(SDL_Renderer* renderer, float x, float y, float scale, SDL_Color color, const std::string& utf8) {
    if (const auto [font, factor] = pick_font(7 * scale); font) {
        draw_game_text(renderer, *font, factor, x, y, color, assets::utf8_to_cp1252(utf8));
        return;
    }
    const std::string text = ascii_spelling(utf8);
    float old_x = 1;
    float old_y = 1;
    SDL_GetRenderScale(renderer, &old_x, &old_y);
    SDL_SetRenderScale(renderer, scale, scale);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 200);
    SDL_RenderDebugText(renderer, x / scale + 1, y / scale + 1, text.c_str());
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderDebugText(renderer, x / scale, y / scale, text.c_str());
    SDL_SetRenderScale(renderer, old_x, old_y);
}

float text_width(const std::string& text, float scale) {
    if (const auto [font, factor] = pick_font(7 * scale); font) {
        float width = 0;
        for (const char ch : assets::utf8_to_cp1252(text)) width += static_cast<float>(font->font.glyphs[static_cast<unsigned char>(ch)].advance);
        return width * factor;
    }
    return static_cast<float>(ascii_spelling(text).size()) * kGlyph * scale;
}

std::string fit_text(std::string text, float width, float scale) {
    if (text_width(text, scale) <= width) return text;
    if (text_width("...", scale) > width) return {};
    while (!text.empty() && text_width(text + "...", scale) > width) {
        auto last = text.size() - 1;
        while (last > 0 && (static_cast<unsigned char>(text[last]) & 0xc0) == 0x80) --last;
        text.resize(last);
    }
    return text + "...";
}

std::string shorten_left(const std::string& text, std::size_t max) {
    if (text.size() <= max || max < 4) return text;
    return "..." + text.substr(text.size() - (max - 3));
}

float ui_scale(SDL_Window* window) {
    return std::max(2.0f, std::round(SDL_GetWindowDisplayScale(window) * 1.5f));
}

}  // namespace o1503::app
