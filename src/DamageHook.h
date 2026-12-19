#pragma once
#include "Traits.h"

namespace CreatureTraits
{
    // Call once from SKSEPluginLoad (after SKSE::AllocTrampoline). Patches the two melee call sites
    // of HitData::Populate (same sites Precision uses). Verifies the call sites first and does
    // nothing (logs why) if they don't look right. Damage is only changed after EnableDamage().
    bool InstallDamageHooks();

    // Call after the data is loaded. Does nothing if NoDamage.txt or Disabled.txt exists.
    void EnableDamage(const Database& a_db);
}
