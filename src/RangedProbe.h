#pragma once

namespace CreatureTraits
{
    // v0.7 PROBE (log only, never changes damage).
    // Scans the game code for every CALL to HitData::Populate, other than the two melee sites we already
    // hook, and puts a forwarding wrapper on up to 6 of them. The wrapper only writes a line to the log
    // (which call site fired, who hit whom, with what, how much damage). This tells us which call site
    // the arrows (and unarmed hits) use, so the real ranged hook can be built on facts.
    // Call after InstallDamageHooks(). Does nothing if Data\SKSE\Plugins\CreatureTraits\NoProbe.txt exists.
    void InstallRangedProbe();
}
