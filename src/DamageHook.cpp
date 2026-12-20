#include "DamageHook.h"
#include "Apply.h"
#include "Weapons.h"
#include "RangedProbe.h"
#include <functional>

namespace CreatureTraits
{
    namespace
    {
        std::atomic<bool>     g_ready{ false };
        std::atomic<std::size_t> g_logged{ 0 };
        constexpr std::size_t kMaxLog = 300;

        // Final multiplier for one melee hit on a managed creature.
        float ComputeFactor(const Profile& p, const WeaponType* wt, bool silver, bool enchanted, bool skipNormal)
        {
            auto val = [&](Trait t) { return p.value[t].value_or(0); };
            auto fam = [&](Trait t) {
                const int r = val(t);
                return r >= 0 ? 1.0f - std::min(r, 99) / 100.0f : 1.0f + (-r) / 100.0f;
            };
            float f = 1.0f;
            if (wt) {
                const int sum = wt->slash + wt->pierce + wt->blunt;
                if (sum > 0) {
                    f = (wt->slash * fam(kSlash) + wt->pierce * fam(kPierce) + wt->blunt * fam(kBlunt)) / static_cast<float>(sum);
                }
            }
            const int  normal  = val(kNormal);
            const bool special = silver || (val(kEnchSpecial) == 1 && enchanted);
            if (normal > 0 && !special && !skipNormal) f *= 1.0f - std::min(normal, 99) / 100.0f;
            const int s = val(kSilver);
            if (silver && s > 0) f *= 1.0f + s / 100.0f;
            return f;
        }


        // Sneak state of the attacker (bit in actorState1). Compiles whichever way CommonLib spells it.
        template <class A> bool GetSneakBit(A* a) { if constexpr (requires { a->actorState1.sneaking; }) return a->actorState1.sneaking != 0; else return false; }
        template <class A> bool SetSneakBit(A* a, bool v) { if constexpr (requires { a->actorState1.sneaking = 1; }) { a->actorState1.sneaking = v ? 1 : 0; return true; } else return false; }
        template <class H> bool IsSneakHit(H* h) { if constexpr (requires { H::Flag::kSneakAttack; h->flags.any(H::Flag::kSneakAttack); }) return h->flags.any(H::Flag::kSneakAttack); else return false; }

        std::atomic<int> g_sneakLogged{ 0 };

        // Sneak switch: a creature with sneak = 0 takes no sneak-attack bonus. The game bakes the bonus into the
        // hit when HitData is filled in, so we fill it in AGAIN with the attacker's sneak bit cleared (and put it back).
        void StripSneakBonus(const Profile& a_prof, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, const std::function<void()>& a_again)
        {
            if (!a_again || !a_prof.value[kSneak] || *a_prof.value[kSneak] != 0) return;
            if (!IsSneakHit(a_hit)) return;
            auto* atk = a_src ? a_src->As<RE::Actor>() : nullptr;
            if (!atk) return;
            const float before = a_hit->totalDamage;
            const bool  was    = GetSneakBit(atk);
            const bool  ok     = SetSneakBit(atk, false);
            if (ok) { a_again(); SetSneakBit(atk, was); }
            if (g_sneakLogged.load() < 60) {
                ++g_sneakLogged;
                const char* tn = a_tgt ? a_tgt->GetName() : nullptr;
                SKSE::log::info("Sneak: bonus removed vs '{}' ({}): {:.1f} -> {:.1f}{}", tn ? tn : "?", a_prof.name, before, a_hit->totalDamage,
                    !ok ? " [could not clear sneak state, nothing changed]" : (IsSneakHit(a_hit) ? " [STILL flagged sneak]" : ""));
            }
        }

        void Adjust(RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, const std::function<void()>& a_again)
        {
            if (!g_ready.load(std::memory_order_relaxed) || !a_hit || !a_tgt) return;
            auto* target = a_tgt->As<RE::Actor>();
            if (!target) return;
            const Profile* prof = ProfileForActor(target);  // null for player / unmanaged
            if (!prof) return;
            StripSneakBonus(*prof, a_hit, a_src, a_tgt, a_again);

            RE::TESObjectWEAP* weapon  = nullptr;
            bool               unarmed = false;
            if (a_wep) {
                auto* obj = a_wep->object;  // (GetObject is a Windows macro)
                weapon = obj ? obj->As<RE::TESObjectWEAP>() : nullptr;
                if (!weapon || weapon->IsStaff()) return;
            } else {
                if (!a_src || !a_src->As<RE::Actor>()) return;  // no weapon: only count real unarmed attacks by actors
                unarmed = true;
            }
            const bool ranged = weapon && (weapon->IsBow() || weapon->IsCrossbow());
            if (weapon && !ranged && !weapon->IsMelee()) return;

            const WeaponType* wt = unarmed ? FindWeaponType("unarmed") : ClassifyWeapon(weapon);
            // Ranged: normal-weapon and silver rules are skipped for now (the arrow is not known at this point).
            const bool silver = weapon && !ranged && IsSilverWeapon(weapon);
            const bool ench   = weapon && !ranged && (a_wep->IsEnchanted() || weapon->formEnchanting != nullptr);
            const float f = ComputeFactor(*prof, wt, silver, ench, ranged);
            if (std::fabs(f - 1.0f) < 0.001f) return;

            const float before = a_hit->totalDamage;
            a_hit->totalDamage    *= f;
            a_hit->physicalDamage *= f;

            if (g_logged.load() < kMaxLog) {
                ++g_logged;
                const char* an = a_src ? a_src->GetName() : nullptr;
                const char* wn = weapon ? weapon->GetName() : "(fists)";
                const char* tn = target->GetName();
                SKSE::log::info("Damage: {} '{}' [{}{}{}{}] -> {} profile '{}': x{:.2f} ({:.1f} -> {:.1f})",
                    an ? an : "?", wn ? wn : "?", wt ? wt->name : "?", ranged ? ", ranged" : "", silver ? ", silver" : "", ench ? ", enchanted" : "",
                    tn ? tn : "?", prof->name, f, before, a_hit->totalDamage);
            }
        }

        struct Hooks
        {
            static void Pop1(RE::HitData* a_this, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, bool a_off)
            {
                _Pop1(a_this, a_src, a_tgt, a_wep, a_off);
                ProbeHit("melee1", a_this, a_src, a_tgt, a_wep);
                Adjust(a_this, a_src, a_tgt, a_wep, [&] { _Pop1(a_this, a_src, a_tgt, a_wep, a_off); });
            }
            static void Pop2(RE::HitData* a_this, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, bool a_off)
            {
                _Pop2(a_this, a_src, a_tgt, a_wep, a_off);
                ProbeHit("melee2", a_this, a_src, a_tgt, a_wep);
                Adjust(a_this, a_src, a_tgt, a_wep, [&] { _Pop2(a_this, a_src, a_tgt, a_wep, a_off); });
            }
            static inline REL::Relocation<decltype(Pop1)> _Pop1;
            static inline REL::Relocation<decltype(Pop2)> _Pop2;
        };

        // The patched byte must be a CALL (E8) to HitData::Populate, or to another plugin's trampoline (FF 25).
        bool CheckCallSite(std::uintptr_t a_site, std::uintptr_t a_populate, const char* a_name)
        {
            const auto* p = reinterpret_cast<const std::uint8_t*>(a_site);
            if (p[0] != 0xE8) {
                SKSE::log::error("DamageHook: {} is not a CALL (byte {:02X}), hook skipped", a_name, p[0]);
                return false;
            }
            std::int32_t rel;
            std::memcpy(&rel, p + 1, sizeof(rel));
            const std::uintptr_t dst = a_site + 5 + static_cast<std::intptr_t>(rel);
            if (dst == a_populate) { SKSE::log::info("DamageHook: {} verified (calls HitData::Populate)", a_name); return true; }
            const auto* d = reinterpret_cast<const std::uint8_t*>(dst);
            if (d[0] == 0xFF && d[1] == 0x25) { SKSE::log::info("DamageHook: {} already hooked by another plugin, chaining", a_name); return true; }
            SKSE::log::error("DamageHook: {} calls an unexpected function, hook skipped", a_name);
            return false;
        }
    }

    bool InstallDamageHooks()
    {
        REL::Relocation<std::uintptr_t> populate{ RELOCATION_ID(42832, 44001) };
        REL::Relocation<std::uintptr_t> hitActor{ RELOCATION_ID(37673, 38627) };       // HitActor
        REL::Relocation<std::uintptr_t> swingTarget{ RELOCATION_ID(37674, 38628) };    // CalculateCurrentHitTargetForWeaponSwing
        const std::uintptr_t site1 = hitActor.address()    + REL::Relocate(0x1B7, 0x1C6);
        const std::uintptr_t site2 = swingTarget.address() + REL::Relocate(0xEB, 0x110);

        const bool ok1 = CheckCallSite(site1, populate.address(), "HitActor call site");
        const bool ok2 = CheckCallSite(site2, populate.address(), "WeaponSwing call site");
        if (!ok1 && !ok2) { SKSE::log::error("DamageHook: no verified call site, weapon damage stays vanilla"); return false; }

        auto& tramp = SKSE::GetTrampoline();
        if (ok1) Hooks::_Pop1 = tramp.write_call<5>(site1, Hooks::Pop1);
        if (ok2) Hooks::_Pop2 = tramp.write_call<5>(site2, Hooks::Pop2);
        SKSE::log::info("DamageHook: installed ({} call site(s))", (ok1 ? 1 : 0) + (ok2 ? 1 : 0));
        return true;
    }

    void ApplyHitScaling(RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, const std::function<void()>& a_again)
    {
        Adjust(a_hit, a_src, a_tgt, a_wep, a_again);
    }

    void EnableDamage(const Database& a_db)
    {
        SetWeaponDatabase(a_db);
        if (std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\NoDamage.txt") ||
            std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\Disabled.txt")) {
            SKSE::log::info("DamageHook: NoDamage.txt/Disabled.txt found, weapon damage NOT changed");
            return;
        }
        g_ready = true;
        SKSE::log::info("DamageHook: weapon damage scaling ACTIVE (melee, ranged, unarmed)");
    }
}
