#pragma once
#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace CreatureTraits
{
    // Column order in Profiles.csv (after "profile" and "managed").
    enum Trait : std::size_t
    {
        kSlash, kPierce, kBlunt,
        kFire, kFrost, kShock, kMagic, kPoison, kDisease,
        kSneak, kIllusion, kSilver, kSun, kNormal, kEnchSpecial,
        kTraitCount
    };

    struct Profile
    {
        std::string                                    name;
        bool                                           managed = true;  // false = leave these creatures to another mod
        std::array<std::optional<int>, kTraitCount>    value;           // empty = leave as vanilla
    };

    struct RaceEntry
    {
        std::string raceId;   // race EditorID
        std::string plugin;
        std::string profile;  // profile name ("" = unassigned)
    };

    struct Database
    {
        std::vector<Profile>                          profiles;
        std::unordered_map<std::string, std::size_t>  profileByName;  // lowercase name -> index
        std::unordered_map<std::string, RaceEntry>    raceById;       // lowercase editorID -> entry
        int                                           problems = 0;
    };

    // Reads Data/SKSE/Plugins/CreatureTraits/Profiles.csv and Races.csv.
    // Every problem is written to CreatureTraits.log; bad values are ignored (treated as blank).
    bool LoadDatabase(Database& a_db);

    // Writes RaceDump.csv: every race in the load order, its keywords and how it resolved
    // (mapped / not managed / NEW = not in Races.csv / unknown profile).
    void DumpRaces(const Database& a_db);
}
