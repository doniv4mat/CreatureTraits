#pragma once
#include "Traits.h"

namespace CreatureTraits
{
    void SetWeaponDatabase(const Database& a_db);

    // Classifies a weapon from its runtime keywords, name and animation type using Rules.csv
    // (first matching rule by priority wins; WeaponOverrides.csv beats rules).
    // Returns the "Vanilla" type (0/0/0) when nothing matches, or nullptr if no such type exists.
    // Results are cached per weapon form.
    const WeaponType* ClassifyWeapon(const RE::TESObjectWEAP* a_weapon);

    // Weapon type by its lower-case name ("unarmed", "bow", ...), or nullptr.
    const WeaponType* FindWeaponType(const std::string& a_lowerName);

    // WeapMaterialSilver / OCF_MatContainsSilver keyword.
    bool IsSilverWeapon(const RE::TESObjectWEAP* a_weapon);

    // Silver arrow/bolt (WeapMaterialSilver / OCF_MatContainsSilver keyword on the ammo).
    bool IsSilverAmmo(const RE::TESAmmo* a_ammo);

    // The ammo the actor currently has equipped (cached for half a second), or nullptr.
    const RE::TESAmmo* LoadedAmmo(RE::Actor* a_actor);

    // Logs every hit the player lands (weapon, class, target profile). No damage change.
    void StartHitLog(const Database& a_db);
}
