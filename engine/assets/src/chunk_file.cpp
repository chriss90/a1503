// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/chunk_file.hpp"

#include <fstream>

namespace a1503::assets {

bool is_chunk_name(Bytes bytes) {
    if (bytes.size() < 12) return false;
    std::size_t length = 0;
    while (length < 12 && bytes[length] != 0) {
        const auto c = bytes[length];
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
        ++length;
    }
    // The name ends at its first zero byte. Some older files (Textures/debug.tex, ScapeIcon.tex)
    // leave whatever was in memory after it, so the rest of the 12 bytes is not checked.
    return length > 0 && length < 12;
}

std::uint16_t read_u16(Bytes bytes, std::size_t offset) {
    if (offset + 2 > bytes.size()) throw FormatError("read past the end of the data");
    return static_cast<std::uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
}

std::uint32_t read_u32(Bytes bytes, std::size_t offset) {
    if (offset + 4 > bytes.size()) throw FormatError("read past the end of the data");
    return static_cast<std::uint32_t>(bytes[offset]) | (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

// A mini-chunk at `at`: 6-byte name, uint16 length; or 0xFF00, then the uint16 length and the content
// 10 bytes after the name. False if it does not fit.
bool read_mini_chunk(Bytes data, std::size_t at, std::size_t& body, std::size_t& length) {
    if (at > data.size() || data.size() - at < 8) return false;
    length = read_u16(data, at + 6);
    body = at + 8;
    if (length == 0xFF00) {
        if (data.size() - at < 10) return false;
        length = read_u16(data, at + 8);
        body = at + 10;
    }
    return length <= data.size() - body;
}

bool starts_with_chunk(Bytes bytes) {
    if (bytes.size() < kChunkHeaderSize || !is_chunk_name(bytes)) return false;
    return read_u32(bytes, 12) <= bytes.size() - kChunkHeaderSize;
}

std::vector<Chunk> parse_chunks(Bytes bytes, std::size_t base_offset) {
    std::vector<Chunk> chunks;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto rest = bytes.subspan(offset);
        if (rest.size() < kChunkHeaderSize) {
            throw FormatError("truncated chunk header at offset " + std::to_string(base_offset + offset));
        }
        if (!is_chunk_name(rest)) {
            throw FormatError("invalid chunk name at offset " + std::to_string(base_offset + offset));
        }
        const std::uint32_t length = read_u32(rest, 12);
        if (length > rest.size() - kChunkHeaderSize) {
            throw FormatError("chunk at offset " + std::to_string(base_offset + offset) + " runs past the end");
        }
        std::size_t name_length = 0;
        while (name_length < 12 && rest[name_length] != 0) ++name_length;
        chunks.push_back(Chunk{std::string(reinterpret_cast<const char*>(rest.data()), name_length),
                               rest.subspan(kChunkHeaderSize, length), base_offset + offset});
        offset += kChunkHeaderSize + length;
    }
    return chunks;
}

std::vector<Chunk> parse_chunks_lenient(Bytes bytes, std::size_t base_offset) {
    std::vector<Chunk> chunks;
    std::size_t offset = 0;
    while (offset < bytes.size() && starts_with_chunk(bytes.subspan(offset))) {
        const auto rest = bytes.subspan(offset);
        const std::uint32_t length = read_u32(rest, 12);
        std::size_t name_length = 0;
        while (name_length < 12 && rest[name_length] != 0) ++name_length;
        chunks.push_back(Chunk{std::string(reinterpret_cast<const char*>(rest.data()), name_length),
                               rest.subspan(kChunkHeaderSize, length), base_offset + offset});
        offset += kChunkHeaderSize + length;
    }
    return chunks;
}

std::vector<Chunk> children(const Chunk& chunk, std::size_t skip) {
    if (skip > chunk.data.size()) throw FormatError("chunk " + chunk.name + " is too short");
    return parse_chunks(chunk.data.subspan(skip), chunk.offset + kChunkHeaderSize + skip);
}

const Chunk* find_root(const std::vector<Chunk>& chunks) {
    for (const auto& chunk : chunks) {
        if (chunk.name.starts_with("ANNO")) return &chunk;
    }
    return nullptr;
}

const Chunk* find(const std::vector<Chunk>& chunks, std::string_view name) {
    for (const auto& chunk : chunks) {
        if (chunk.name == name) return &chunk;
    }
    return nullptr;
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path.string());
    in.seekg(0, std::ios::end);
    const auto size = static_cast<std::size_t>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(size);
    if (size > 0 && !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return bytes;
}

}  // namespace a1503::assets
