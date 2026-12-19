#pragma once
#include "Traits.h"

namespace CreatureTraits
{
    // Step 1 of weapon damage: ONLY LOGS. Every hit the player lands is written to the log with the
    // weapon, its class and weights, the target's race/profile and the hit flags. Changes no damage.
    void StartHitLog(const Database& a_db);
}
