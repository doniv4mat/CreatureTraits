#pragma once

namespace CreatureTraits
{
    // Arrows/bolts and unarmed attacks reach the game's hit calculation (HitData::Populate) through call sites
    // other than the two melee ones. This scans the game code for them at startup and puts our damage scaling on each
    // (up to 6). Call after InstallDamageHooks(). Skipped if Data\SKSE\Plugins\CreatureTraits\NoProbe.txt or Disabled.txt exists.
    void InstallRangedProbe();
}
