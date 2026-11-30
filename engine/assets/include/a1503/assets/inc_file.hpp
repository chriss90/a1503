// SPDX-License-Identifier: GPL-3.0-or-later
// The *.inc files beside each .tex: chunk ANNO > ACCESS holding zero-terminated entries
// "name,texture id", e.g. "image001.pcx,1". They name the textures of the .tex file.
#pragma once

#include "a1503/assets/chunk_file.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace a1503::assets {

struct IncEntry {
    std::string name;
    std::uint32_t texture_id = 0;
};

std::vector<IncEntry> parse_inc(Bytes bytes);
std::vector<IncEntry> load_inc(const std::filesystem::path& path);

}  // namespace a1503::assets
