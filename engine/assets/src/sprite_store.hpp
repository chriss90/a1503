// SPDX-License-Identifier: GPL-3.0-or-later
// Internal helpers shared by the readers of Anlagen.dat and Figuren.dat: chunk headers read from
// disk (the files are 200-280 MB; only their indexes are loaded) and their palettes.
#pragma once

#include "o1503/assets/chunk_file.hpp"
#include "o1503/assets/gfx_file.hpp"

#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace o1503::assets::detail {

struct Header {
    std::string name;
    std::uint64_t data_offset = 0;
    std::uint64_t length = 0;
};

// Reads the chunk header at `offset`; false if there is none (end, broken name, too long).
inline bool read_header(std::ifstream& in, std::uint64_t offset, std::uint64_t end, Header& header) {
    if (offset + kChunkHeaderSize > end) return false;
    std::uint8_t raw[kChunkHeaderSize];
    in.seekg(static_cast<std::streamoff>(offset));
    if (!in.read(reinterpret_cast<char*>(raw), kChunkHeaderSize)) return false;
    const Bytes bytes(raw, kChunkHeaderSize);
    if (!is_chunk_name(bytes)) return false;
    const std::uint32_t length = read_u32(bytes, 12);
    if (offset + kChunkHeaderSize + length > end) return false;
    std::size_t name_length = 0;
    while (name_length < 12 && raw[name_length] != 0) ++name_length;
    header.name.assign(reinterpret_cast<const char*>(raw), name_length);
    header.data_offset = offset + kChunkHeaderSize;
    header.length = length;
    return true;
}

inline std::vector<std::uint8_t> read_range(std::ifstream& in, std::uint64_t offset, std::uint64_t length) {
    std::vector<std::uint8_t> data(static_cast<std::size_t>(length));
    in.seekg(static_cast<std::streamoff>(offset));
    if (length > 0 && !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(length))) {
        throw FormatError("cannot read " + std::to_string(length) + " bytes at " + std::to_string(offset));
    }
    return data;
}

inline std::string zero_terminated(Bytes bytes) {
    std::size_t length = 0;
    while (length < bytes.size() && bytes[length] != 0) ++length;
    return std::string(reinterpret_cast<const char*>(bytes.data()), length);
}

inline void parse_palettes(Bytes data, std::map<std::uint32_t, Palette>& palettes) {
    for (const auto& entry : parse_chunks_lenient(data)) {
        if (entry.name != "ENTRY" || entry.data.size() < 16 + 1024) continue;
        const auto id = read_u32(entry.data, 4);
        // Mini-chunk: 6-byte name "BODY", uint16 length, then the colours.
        if (zero_terminated(entry.data.subspan(8, 6)) != "BODY" || read_u16(entry.data, 14) < 1024) {
            throw FormatError("palette " + std::to_string(id) + " without BODY");
        }
        palettes[id] = parse_palette(id, entry.data.subspan(16, 1024));
    }
}

}  // namespace o1503::assets::detail
