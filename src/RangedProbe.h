#pragma once

namespace CreatureTraits
{
    // v0.8: the extra hit routes found by the v0.7 probe (arrows/bolts, unarmed) now also get damage scaling.
    // (v0.7 PROBE text follows)
    // Scans the game code for every CALL to HitData::Populate, other than the two melee sites we already
    // hook, and puts a forwarding wrapper on up to 6 of them. The wrapper only writes a line to the log
    // (which call site fired, who hit whom, with what, how much damage). This tells us which call site
    // the arrows (and unarmed hits) use, so the real ranged hook can be built on facts.
    // Call after InstallDamageHooks(). Does nothing if Data\SKSE\Plugins\CreatureTraits\NoProbe.txt exists.
    void InstallRangedProbe();
}

namespace CreatureTraits
{
    // v0.9 PROBES (log only): what HitData holds on sneak attacks, and which magic effects land on creatures.
    // Logs a line for the player's hits (first 40 sneaking hits and first 15 normal hits).
    void ProbeHit(const char* a_site, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep);
    // Listens for magic effects applied by the player (first 60) and logs school/archetype.
    void StartMagicProbe();
    // Writes which HitData fields exist in this CommonLib build.
    void LogHitDataFields();
}
