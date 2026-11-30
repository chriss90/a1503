// SPDX-License-Identifier: GPL-3.0-or-later
// Texte.dat: the game's texts, Windows-1252, CRLF. Sections start with "[NAME]"; their lines are
// either "id:text" (buildings, goods) or plain text in a fixed order (menus).
// Languages/Texte.dat holds the installed language, Texte.dat at the top the German original.
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace o1503::assets {

std::string cp1252_to_utf8(std::string_view text);
// The other way (for the game's fonts); code points Windows-1252 lacks become '?'.
std::string utf8_to_cp1252(std::string_view text);

class TextFile {
public:
    static TextFile parse(std::string_view cp1252_text);
    static TextFile load(const std::filesystem::path& path);

    // The lines of a section (UTF-8), or nullptr.
    const std::vector<std::string>* section(std::string_view name) const;
    // Line `index` of a section, or `fallback`.
    std::string line(std::string_view section_name, std::size_t index, std::string_view fallback) const;
    // The text of entry "id:text" in a section.
    std::optional<std::string> entry(std::string_view section_name, int id) const;

    std::size_t section_count() const { return sections_.size(); }

private:
    std::map<std::string, std::vector<std::string>, std::less<>> sections_;
};

}  // namespace o1503::assets
