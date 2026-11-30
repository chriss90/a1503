// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <utility>

namespace a1503::tool {

int scenario_diff(const std::filesystem::path& before, const std::filesystem::path& after, std::ostream& out,
                  std::optional<std::pair<int, int>> city_filter = std::nullopt);

}  // namespace a1503::tool
