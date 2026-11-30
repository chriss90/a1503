// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_folder.hpp"

#include <system_error>

namespace o1503::app {

namespace fs = std::filesystem;

namespace {

constexpr int kParentLevels = 6;  // bin/a1503.app/Contents/Resources -> the source tree

void add_with_subfolders(std::vector<fs::path>& out, const fs::path& base) {
    if (base.empty()) return;
    out.push_back(base);
    out.push_back(base / "Anno 1503 - History Edition");
    out.push_back(base / "Anno 1503");
}

}  // namespace

bool is_game_folder(const fs::path& folder) {
    std::error_code ec;
    return fs::is_regular_file(folder / "ToolGfx" / "Startup.tex", ec);
}

std::vector<fs::path> candidate_folders(const FolderSearch& search) {
    std::vector<fs::path> out;
    // An explicit choice is taken as it is: a wrong --data must not silently fall back to another copy.
    if (search.command_line) {
        out.push_back(*search.command_line);
        return out;
    }
    if (search.environment) out.push_back(*search.environment);
    if (search.saved) out.push_back(*search.saved);

    fs::path dir = search.executable_dir;
    for (int level = 0; level <= kParentLevels && !dir.empty(); ++level) {
        add_with_subfolders(out, dir);
        const auto parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    add_with_subfolders(out, search.working_dir);
    return out;
}

std::optional<fs::path> find_game_folder(const FolderSearch& search) {
    for (const auto& folder : candidate_folders(search)) {
        if (is_game_folder(folder)) {
            std::error_code ec;
            const auto canonical = fs::weakly_canonical(folder, ec);
            return ec ? folder : canonical;
        }
    }
    return std::nullopt;
}

fs::path texts_file(const fs::path& game_folder) {
    std::error_code ec;
    const auto translated = game_folder / "Languages" / "Texte.dat";
    if (fs::is_regular_file(translated, ec)) return translated;
    return game_folder / "Texte.dat";
}

}  // namespace o1503::app
