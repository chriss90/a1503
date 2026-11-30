// SPDX-License-Identifier: GPL-3.0-or-later
// The chunk container of Anno 1503's binary files (.tex, .inc, Figuren*.dat, Anlagen.dat, ...).
//
// A chunk is a 16-byte header followed by its data:
//   char     name[12]   upper-case ASCII (A-Z, 0-9, _), ended by a zero byte; the bytes after it are
//                       usually zero, but some older files leave garbage there
//   uint32le length     length of the data that follows
// A file is one chunk "ANNO" whose data holds further chunks. Some chunks (COLOR, TEXTURE) begin with
// 8 bytes of their own (uint32 0, uint32 id) before their child chunks.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace a1503::assets {

using Bytes = std::span<const std::uint8_t>;

class FormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct Chunk {
    std::string name;
    Bytes data;          // the chunk's data, without the header
    std::size_t offset;  // offset of the header in the parsed buffer (for messages and tools)
};

inline constexpr std::size_t kChunkHeaderSize = 16;

// True if the 12 bytes at the start of `bytes` are a valid chunk name.
bool is_chunk_name(Bytes bytes);

// True if `bytes` starts with a chunk header whose length fits into `bytes`.
bool starts_with_chunk(Bytes bytes);

// Splits `bytes` into consecutive chunks. Throws FormatError when a header is broken or a length
// runs past the end. `base_offset` is added to Chunk::offset.
std::vector<Chunk> parse_chunks(Bytes bytes, std::size_t base_offset = 0);

// Like parse_chunks, but stops quietly at the first broken header instead of throwing. For files
// with data after their chunks (the island files *.scp end with bytes that are no chunk).
std::vector<Chunk> parse_chunks_lenient(Bytes bytes, std::size_t base_offset = 0);

// Reads the payload offset and length of a mini-chunk with a 6-byte name and a 16-bit length.
// Returns false when the header or payload is truncated.
bool read_mini_chunk(Bytes bytes, std::size_t offset, std::size_t& body, std::size_t& length);

// The children of a chunk: its data parsed as chunks, after skipping the first `skip` bytes.
std::vector<Chunk> children(const Chunk& chunk, std::size_t skip = 0);

// The file's root chunk: "ANNO", or "ANNOADDON1" in files saved by the add-on. nullptr if none.
const Chunk* find_root(const std::vector<Chunk>& chunks);

// The first chunk named `name`, or nullptr.
const Chunk* find(const std::vector<Chunk>& chunks, std::string_view name);

// Reads a whole file. Throws std::runtime_error when it cannot be read.
std::vector<std::uint8_t> read_file(const std::filesystem::path& path);

// Little-endian readers with bounds checks (throw FormatError).
std::uint16_t read_u16(Bytes bytes, std::size_t offset);
std::uint32_t read_u32(Bytes bytes, std::size_t offset);

}  // namespace a1503::assets
