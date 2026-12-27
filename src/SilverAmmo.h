#pragma once
#include "PCH.h"

namespace CreatureTraits
{
    // Keeps the keyword CT_SilverAmmo (record in Creature_Traits.esp, local ID 0x0A00) on the player
    // exactly while silver ammo is equipped. The arrow-resist perks check it on the attacker so
    // silver arrows/bolts are not reduced, whatever bow or crossbow fires them.
    void StartSilverAmmo();
    void RefreshSilverAmmo();
}
