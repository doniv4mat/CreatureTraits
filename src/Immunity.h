#pragma once
#include "Traits.h"

namespace CreatureTraits
{
    // Illusion switch: profiles with illusion = 0 are immune to illusion-school effects
    // (Calm, Fear, Frenzy, Rally, Pacify, Enthrall, ...). Any such effect that lands on them is dispelled
    // at once (event), and the 2-second sweep removes any that slipped through.
    void StartIllusionGuard();

    // Dispels every active illusion-school effect on the actor. Called by the sweep for immune creatures.
    void DispelIllusionEffects(RE::Actor* a_actor);
}
