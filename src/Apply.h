#pragma once
#include "Traits.h"

namespace CreatureTraits
{
    // Phase 1: sets Fire/Frost/Shock/Magic/Poison/Disease resist actor values of NPC actors
    // to the profile's FINAL values. Idempotent: delta = target - current, so running it
    // again (or after a save/load) never stacks.
    // a_db must outlive the game session. Does nothing if Disabled.txt exists next to the CSVs.
    void StartApplying(const Database& a_db);

    // Profile of a managed creature's race, or nullptr (player, unmanaged or unknown race).
    const Profile* ProfileForActor(RE::Actor* a_actor);
}
