// SPDX-License-Identifier: GPL-3.0-or-later
// Data/BGruppen.dat (text, Windows-1252): the wares' prices and the five classes of inhabitants.
//
//   [WAREN]     "Id: EISENERZ" then "Preis: 15": a ware (its WARETYPE name) and its price in gold
//   [BGRUPPE]   per class "BGruppeNr: PIONIER", "Wohnmax: 8" (inhabitants a house holds at most),
//               "NahrungTab", "BedarfTab", "InfraTab": 21 moods (-2..2) each, "VermehrTab": 5 numbers,
//               then the needs, each "Ware" (a ware, or a building: WIRTSHAUS, KAPELLE, ...),
//               "Menge" (tons per 100 inhabitants per minute for a ware: so the game's figures of how
//               many inhabitants one workshop supplies come out, e.g. a salt works' 6 t/min for 3000
//               pioneers needing 0.2), "Priority" (HIGH, NORMAL, LOW) and "Force" (TRUE: they need it;
//               FALSE: only to rise to the next class, "Aufstieg !!" in the file's comments)
//   [BAUSTUFEN] "Stufe: INFRA_STUFE_1A, 0, 30": a building level (Anlagen.dat INFRAMIN), the class
//               (0 pioneers .. 4 aristocrats) and how many of it a city needs for it;
//               "Wissen: INFRA_STUFE_2B, 20" ties a population level to a knowledge cap.
// Lines may end in a comment after ';'.
#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace a1503::assets {

struct Need {
    std::string ware;  // a WARETYPE name, or a building (WIRTSHAUS, KAPELLE, SCHULE, ...)
    double amount = 0; // Menge
    std::string priority;
    bool force = false;
};

struct PeopleClass {
    std::string name;  // PIONIER, SIEDLER, BUERGER, KAUFLEUTE, ARISTOKRATEN: also their houses' PRODTYPE
    int max_inhabitants = 0;
    std::vector<int> food_moods;     // NahrungTab
    std::vector<int> goods_moods;    // BedarfTab
    std::vector<int> building_moods; // InfraTab
    std::vector<double> growth;      // VermehrTab
    std::vector<Need> needs;
    bool no_upgrade = false;    // NoUpgrade: TRUE
    bool no_downgrade = false;  // NoDowngrade: TRUE
};

struct BuildingLevel {
    int people = 0;       // index into BGruppen::classes
    int inhabitants = 0;  // of that class (or a higher one) in the city
};

struct BGruppen {
    std::map<std::string, int, std::less<>> prices;  // by ware name
    std::map<std::string, std::array<int, 6>, std::less<>> retail_bonuses;  // by ware and island climate
    std::map<std::string, std::array<int, 3>, std::less<>> retail_price_levels;  // raw PreisLevel values
    std::vector<PeopleClass> classes;
    std::map<std::string, BuildingLevel, std::less<>> levels;  // by INFRAMIN name
    std::map<std::string, int, std::less<>> knowledge_caps;    // by population level
    const PeopleClass* find_class(std::string_view name) const;
};

BGruppen parse_bgruppen(std::string_view text);
BGruppen load_bgruppen(const std::filesystem::path& path);

}  // namespace a1503::assets
