# CreatureTraits

## v0.17.0
- Needs the new Creature_Traits.esp and CT_Perks_DISTR.ini (delete CT_ArrowResist_DISTR.ini).
- Arrow/bolt perks now separate bow and crossbow (columns `bow` / `crossbow` in Profiles.csv; blank = pierce), give silver weapon OR silver ammo
  one silver bonus (the profile's `silver` value) and still apply pierce to silver.
- Sneak rule: profiles with sneak = 0 get the marker perk CT_NoSneak; the DLL adds the perk CT_SneakGate to the player, which sets the
  sneak-attack multiplier to 1 against marked targets.
- The DLL keeps two keywords on the player: CT_SilverAmmo and CT_Crossbow (log lines "Markers: ...").

## v0.16.1
- SilverAmmo: keyword lookup also falls back to the editor ID, and the log says whether Creature_Traits.esp is loaded and whether CT_SilverAmmo was found.

## v0.16.0
- Silver ammo: while silver arrows/bolts are equipped the player carries the keyword `CT_SilverAmmo` (from Creature_Traits.esp).
  The arrow-resist perks check it on the attacker, so silver ammo is not reduced from any bow or crossbow.
  Needs the new Creature_Traits.esp (log line "SilverAmmo: listening for ammo equip" confirms it was found).

## v0.15.0
- Arrows and bolts are scaled in the hit data again (same place as melee). This only works while no other mod rewrites
  arrow damage afterwards: keep the critical-damage mods (Comprehensive Critical Damage Fix, Critical Hits Tweak) OFF,
  and keep Know Your Enemy 2 OFF (it stacks on top of this).
- Removed: the health-change probe, the 150 ms watch thread and most diagnostic log lines.
- Not done yet: sneak-attack rules (undead/constructs take no sneak bonus).


Data-driven creature trait system for Skyrim SE/AE (SKSE plugin).

v0.1.0 only writes `WeaponDump.csv` (all weapons with their final runtime keywords) to
`Documents\My Games\Skyrim Special Edition\SKSE\`. It changes no gameplay.
