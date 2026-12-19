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

    struct WeaponType
    {
        std::string name;
        int         slash = 0, pierce = 0, blunt = 0;  // weights, sum 100 (0/0/0 = vanilla, no split)
    };

    struct Rule
    {
        enum class Kind { Keyword, NameIs, NameContains, AnimationType };
        int         priority = 0;
        Kind        kind = Kind::Keyword;
        std::string pattern;  // lowercase
        std::string type;     // lowercase weapon type name
    };

    // Actor-level rules for creatures whose RACE says nothing (e.g. ghosts that use a humanoid race).
    struct ActorRule
    {
        enum class Kind { Keyword, NameContains };
        Kind        kind = Kind::Keyword;
        std::string pattern;  // lowercase
        std::string profile;  // profile name
    };

    struct Database
    {
        std::vector<ActorRule>                        actorRules;
        std::vector<Rule>                             rules;          // sorted by priority (stable)
        std::unordered_map<std::string, WeaponType>   weaponTypes;    // lowercase type name
        std::unordered_map<std::string, std::string>  weaponByKey;    // overrides only: "plugin|LOCALID" (lowercase) -> lowercase type name
        std::vector<Profile>                          profiles;
        std::unordered_map<std::string, std::size_t>  profileByName;  // lowercase name -> index
        std::unordered_map<std::string, RaceEntry>    raceById;       // lowercase editorID -> entry
        int                                           problems = 0;
    };

    // Reads Data/SKSE/Plugins/CreatureTraits/Profiles.csv and Races.csv.
    // Every problem is written to CreatureTraits.log; bad values are ignored (treated as blank).
    bool LoadDatabase(Database& a_db);

    // Reads WeaponTypes.csv, Rules.csv and (optional) WeaponOverrides.csv from the same folder.
    bool LoadWeaponData(Database& a_db);

    // Writes RaceDump.csv: every race in the load order, its keywords and how it resolved
    // (mapped / not managed / NEW = not in Races.csv / unknown profile).
    void DumpRaces(const Database& a_db);
}
