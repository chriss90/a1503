// SPDX-License-Identifier: GPL-3.0-or-later
// Finds the folder with the original game's data. a1503 brings no game files; it reads those of
// the player's own installation (Ubisoft's "Anno 1503 History Edition" or the original CD version).
#pragma once

#include <filesystem>
#include <optional>
#include <vector>

namespace o1503::app {

inline constexpr const char* kDataEnvVar = "A1503_DATA";
inline constexpr const char* kLegacyDataEnvVar = "OPEN1503_DATA";

// True if `folder` holds the files a1503 needs (ToolGfx/Startup.tex).
bool is_game_folder(const std::filesystem::path& folder);

struct FolderSearch {
    std::optional<std::filesystem::path> command_line;  // --data
    std::optional<std::filesystem::path> environment;   // A1503_DATA
    std::optional<std::filesystem::path> saved;         // chosen before, kept in the user data folder
    std::filesystem::path executable_dir;               // searched with its parents
    std::filesystem::path working_dir;
};

// The folders to try, in order. Each base folder is tried itself and with the usual installation
// folder names below it ("Anno 1503 - History Edition", "Anno 1503").
std::vector<std::filesystem::path> candidate_folders(const FolderSearch& search);

// The first candidate that is a game folder.
std::optional<std::filesystem::path> find_game_folder(const FolderSearch& search);

// The texts in the installed language (Languages/Texte.dat), else the German original (Texte.dat).
std::filesystem::path texts_file(const std::filesystem::path& game_folder);

}  // namespace o1503::app
