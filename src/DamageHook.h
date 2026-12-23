#pragma once
#include "Traits.h"

namespace CreatureTraits
{
    // Call once from SKSEPluginLoad (after SKSE::AllocTrampoline). Patches the two melee call sites
    // of HitData::Populate (same sites Precision uses). Verifies the call sites first and does
    // nothing (logs why) if they don't look right. Damage is only changed after EnableDamage().
    bool InstallDamageHooks();

    // Scales a finished HitData for a managed target (melee, bow/crossbow, unarmed). Does nothing until EnableDamage().
    void ApplyHitScaling(int a_route, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep);

    // Diagnostic: hooks ModActorValue once, from the first non-player Character seen. Logs big health losses with their caller.
    void InstallHealthDeltaProbe(RE::Actor* a_actor);

    // Call after the data is loaded. Does nothing if NoDamage.txt or Disabled.txt exists.
    void EnableDamage(const Database& a_db);
}
