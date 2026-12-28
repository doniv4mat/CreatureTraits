#pragma once
#include "PCH.h"

namespace CreatureTraits
{
    // Markers and perks the DLL keeps on the PLAYER so the perks in Creature_Traits.esp can react to what the player is using:
    //   keyword CT_SilverAmmo (0x0A00)  while silver arrows/bolts are equipped
    //   keyword CT_Crossbow   (0x0A01)  while a crossbow is equipped
    //   perk    CT_SneakGate  (0x0B01)  always (removes the sneak-attack bonus on targets carrying CT_NoSneak)
    void StartSilverAmmo();
    void RefreshSilverAmmo();
}
