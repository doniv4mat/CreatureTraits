# CreatureTraits

## v0.15.0
- Arrows and bolts are scaled in the hit data again (same place as melee). This only works while no other mod rewrites
  arrow damage afterwards: keep the critical-damage mods (Comprehensive Critical Damage Fix, Critical Hits Tweak) OFF,
  and keep Know Your Enemy 2 OFF (it stacks on top of this).
- Removed: the health-change probe, the 150 ms watch thread and most diagnostic log lines.
- Not done yet: sneak-attack rules (undead/constructs take no sneak bonus).


Data-driven creature trait system for Skyrim SE/AE (SKSE plugin).

v0.1.0 only writes `WeaponDump.csv` (all weapons with their final runtime keywords) to
`Documents\My Games\Skyrim Special Edition\SKSE\`. It changes no gameplay.
