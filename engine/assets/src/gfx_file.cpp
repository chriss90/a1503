// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/gfx_file.hpp"

namespace a1503::assets {

namespace {

constexpr std::size_t kHeadSize = 36;

std::int16_t to_i16(std::uint16_t value) { return static_cast<std::int16_t>(value); }

}  // namespace

TextureHeader parse_texture_header(Bytes head) {
    if (head.size() < kHeadSize) throw FormatError("texture HEAD is too short");
    TextureHeader header;
    header.width = read_u16(head, 0);
    header.height = read_u16(head, 2);
    header.palette = read_u16(head, 4);
    header.bits = read_u16(head, 6);
    std::size_t length = 0;
    while (length < 10 && head[10 + length] != 0) ++length;
    header.format_name.assign(reinterpret_cast<const char*>(head.data() + 10), length);
    // Older files may leave a garbage byte after the 7 characters (Textures/debug.tex: "BSH_RGBH").
    if (header.format_name.starts_with("TEX_RGB")) {
        header.format = PixelFormat::Raw;
        header.format_name = "TEX_RGB";
    } else if (header.format_name.starts_with("BSH_RGB")) {
        header.format = PixelFormat::RunLength;
        header.format_name = "BSH_RGB";
    }
    header.hot_x = to_i16(read_u16(head, 24));
    header.hot_y = to_i16(read_u16(head, 26));
    return header;
}

IndexedImage decode_pixels(const TextureHeader& header, Bytes body) {
    IndexedImage image;
    image.width = header.width;
    image.height = header.height;
    const auto count = static_cast<std::size_t>(header.width) * header.height;
    image.indices.assign(count, 0);
    image.alpha.assign(count, 0);

    if (header.bits != 8) throw FormatError("unsupported bit depth " + std::to_string(header.bits));

    switch (header.format) {
    case PixelFormat::Raw:
        if (body.size() < count) throw FormatError("TEX_RGB body is too short");
        std::copy_n(body.begin(), count, image.indices.begin());
        std::fill(image.alpha.begin(), image.alpha.end(), std::uint8_t{255});
        return image;

    case PixelFormat::RunLength: {
        std::size_t pos = 0;
        std::size_t x = 0;
        std::size_t y = 0;
        const std::size_t width = header.width;
        const std::size_t height = header.height;
        while (pos < body.size()) {
            const std::uint8_t skip = body[pos++];
            if (skip == 0xFF) return image;
            if (skip == 0xFE) {
                x = 0;
                ++y;
                continue;
            }
            if (pos >= body.size()) throw FormatError("BSH_RGB run without a length");
            const std::size_t run = body[pos++];
            x += skip;
            if (pos + run > body.size()) throw FormatError("BSH_RGB run past the end of the data");
            if (y >= height || x + run > width) throw FormatError("BSH_RGB run outside the image");
            const std::size_t at = y * width + x;
            std::copy_n(body.begin() + static_cast<std::ptrdiff_t>(pos), run, image.indices.begin() + static_cast<std::ptrdiff_t>(at));
            std::fill_n(image.alpha.begin() + static_cast<std::ptrdiff_t>(at), run, std::uint8_t{255});
            pos += run;
            x += run;
        }
        throw FormatError("BSH_RGB without end marker");
    }

    case PixelFormat::Unknown:
        break;
    }
    throw FormatError("unknown pixel format \"" + header.format_name + "\"");
}

RgbaImage to_rgba(const IndexedImage& image, const Palette& palette) {
    RgbaImage out;
    out.width = image.width;
    out.height = image.height;
    out.pixels.resize(image.indices.size());
    for (std::size_t i = 0; i < image.indices.size(); ++i) {
        Rgba color = palette.colors[image.indices[i]];
        color.a = image.alpha[i];
        out.pixels[i] = color;
    }
    return out;
}

Palette parse_palette(std::uint32_t id, Bytes body) {
    if (body.size() < 256 * 4) throw FormatError("palette BODY is too short");
    Palette palette;
    palette.id = id;
    for (std::size_t i = 0; i < 256; ++i) {
        palette.colors[i] = Rgba{body[i * 4 + 2], body[i * 4 + 1], body[i * 4], 255};
    }
    return palette;
}

GfxFile GfxFile::load(const std::filesystem::path& path) {
    try {
        return from_bytes(read_file(path));
    } catch (const FormatError& error) {
        throw FormatError(path.string() + ": " + error.what());
    }
}

GfxFile GfxFile::from_bytes(std::vector<std::uint8_t> bytes) {
    GfxFile file;
    file.bytes_ = std::move(bytes);
    file.parse();
    return file;
}

void GfxFile::parse() {
    const auto top = parse_chunks(bytes_);
    const Chunk* root = find_root(top);
    if (!root) throw FormatError("no ANNO chunk");

    for (const auto& chunk : children(*root)) {
        if (chunk.name == "COLOR") {
            const auto id = read_u32(chunk.data, 4);
            const auto parts = children(chunk, 8);
            const Chunk* body = find(parts, "BODY");
            if (!body) throw FormatError("COLOR without BODY");
            palettes_.push_back(parse_palette(id, body->data));
        } else if (chunk.name == "TEXTURE") {
            const auto parts = children(chunk, 8);
            const Chunk* head = find(parts, "HEAD");
            const Chunk* body = find(parts, "BODY");
            if (!head || !body) throw FormatError("TEXTURE without HEAD or BODY");
            textures_.push_back(TextureRef{read_u32(chunk.data, 4), parse_texture_header(head->data), body->data});
        }
    }
}

const Palette* GfxFile::palette(std::uint32_t id) const {
    for (const auto& palette : palettes_) {
        if (palette.id == id) return &palette;
    }
    return nullptr;
}

IndexedImage GfxFile::decode(std::size_t index) const {
    const auto& texture = textures_.at(index);
    return decode_pixels(texture.header, texture.body);
}

RgbaImage GfxFile::decode_rgba(std::size_t index) const {
    const auto& texture = textures_.at(index);
    const Palette* pal = palette(texture.header.palette);
    if (!pal) {
        if (palettes_.empty()) throw FormatError("file has no palette");
        pal = &palettes_.front();
    }
    return to_rgba(decode(index), *pal);
}

std::optional<std::size_t> GfxFile::find_by_size(int width, int height) const {
    for (std::size_t i = 0; i < textures_.size(); ++i) {
        if (textures_[i].header.width == width && textures_[i].header.height == height) return i;
    }
    return std::nullopt;
}

}  // namespace a1503::assets
