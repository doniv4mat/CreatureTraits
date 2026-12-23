#include "DamageHook.h"
#include "Apply.h"
#include "Weapons.h"
#include <chrono>
#include <memory>
#include <thread>
#include <windows.h>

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
                return r >= 0 ? 1.0f - std::min(r, 100) / 100.0f : 1.0f + (-r) / 100.0f;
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
            if (normal > 0 && !special && !skipNormal) f *= 1.0f - std::min(normal, 100) / 100.0f;
            const int s = val(kSilver);
            if (silver && s > 0) f *= 1.0f + s / 100.0f;
            return f;
        }



        // ---- Diagnostic (v0.14.0): who really takes health off a creature? ----
        thread_local bool            t_inHealth = false;     // true while our HandleHealthDamage hook is running the original
        std::atomic<std::uint32_t>   g_shotId{ 0 };          // last target of a player hit seen by HandleHealthDamage
        std::atomic<std::int64_t>    g_shotTick{ 0 };        // when (ms, steady clock)

        std::int64_t NowMs()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        std::string Where(void* a_addr)
        {
            HMODULE m = nullptr;
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(a_addr), &m) && m) {
                wchar_t buf[MAX_PATH]{};
                GetModuleFileNameW(m, buf, MAX_PATH);
                const auto name = std::filesystem::path(buf).filename().string();
                return std::format("{}+0x{:X}", name, reinterpret_cast<std::uintptr_t>(a_addr) - reinterpret_cast<std::uintptr_t>(m));
            }
            return "?";
        }

        using ModFn = void (*)(RE::ActorValueOwner*, RE::ACTOR_VALUE_MODIFIER, RE::ActorValue, float);
        ModFn                g_modOrig = nullptr;
        std::uintptr_t       g_avoOffset = 0;   // distance from an Actor to its ActorValueOwner part, measured at run time
        std::atomic<bool>    g_modInstalled{ false };

        // Sits on ActorValueOwner::ModActorValue (the call every health change goes through). Logs, never changes anything,
        // and touches nothing of the actor except its form id (a plain field read).
        void ModProbe(RE::ActorValueOwner* a_this, RE::ACTOR_VALUE_MODIFIER a_mod, RE::ActorValue a_av, float a_value)
        {
            static std::atomic<int> s_n{ 0 };
            if (a_av == RE::ActorValue::kHealth && a_value < -5.0f && a_this && g_ready.load(std::memory_order_relaxed)) {
                const auto* actor = reinterpret_cast<const RE::Actor*>(reinterpret_cast<std::uintptr_t>(a_this) - g_avoOffset);
                const RE::FormID id = actor->GetFormID();
                if (id != 0x14 && s_n.fetch_add(1) < 300) {
                    void*  fr[8]{};
                    const USHORT cnt = CaptureStackBackTrace(1, 8, fr, nullptr);
                    std::string chain;
                    for (USHORT i = 0; i < cnt; ++i) { chain += Where(fr[i]); chain += i + 1 < cnt ? " < " : ""; }
                    const auto since = NowMs() - g_shotTick.load();
                    SKSE::log::info("HealthDelta: actor {:08X} modifier {} value {:.1f} | inOurHook {} | lastShotTarget {} {}ms ago | {}",
                        id, static_cast<int>(a_mod), a_value, t_inHealth ? 1 : 0, g_shotId.load() == id ? "SAME" : "other", since, chain);
                }
            }
            g_modOrig(a_this, a_mod, a_av, a_value);
        }

        std::atomic<std::uint32_t> g_lastScaledTarget{ 0 };
        std::atomic<std::uint64_t> g_lastScaledTime{ 0 };

        // Arrows and bolts: the damage that is finally taken off a creature's health does not follow the number in the
        // hit data (log evidence: hit scaled to 1.5, health lost 975). So bow and crossbow hits are scaled HERE, at the
        // last step, where every arrow ends up whichever route it took. Melee and fists are still scaled in the hit data.
        struct HealthHook
        {
            static void Fn(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage)
            {
                static std::atomic<int> s_n{ 0 };
                InstallHealthDeltaProbe(a_this);
                if (a_this && a_attacker && a_attacker->IsPlayerRef() && a_damage < 0.0f) {
                    g_shotId.store(a_this->GetFormID());
                    g_shotTick.store(NowMs());
                }
                float       dmg = a_damage;
                float       factor = 1.0f;
                const char* wn = nullptr;
                const char* an = nullptr;
                const char* pn = nullptr;
                bool        silver = false;
                if (g_ready.load(std::memory_order_relaxed) && a_this && a_attacker && a_damage < 0.0f) {
                    if (const Profile* prof = ProfileForActor(a_this)) {
                        auto* entry  = a_attacker->GetEquippedEntryData(false);
                        auto* weapon = (entry && entry->object) ? entry->object->As<RE::TESObjectWEAP>() : nullptr;
                        if (weapon && (weapon->IsBow() || weapon->IsCrossbow())) {
                            const RE::TESAmmo* ammo = a_attacker->IsPlayerRef() ? LoadedAmmo(a_attacker) : nullptr;
                            static const bool s_silverBow = std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\SilverBowRule.txt");
                            silver = s_silverBow ? IsSilverWeapon(weapon) : (ammo && IsSilverAmmo(ammo));
                            const bool ench = entry->IsEnchanted() || weapon->formEnchanting != nullptr;
                            factor = ComputeFactor(*prof, ClassifyWeapon(weapon), silver, ench, false);
                            if (std::fabs(factor - 1.0f) >= 0.001f) {
                                dmg = a_damage * factor;
                                wn = weapon->GetName();
                                an = ammo ? ammo->GetName() : nullptr;
                                pn = prof->name.c_str();
                            }
                        }
                    }
                }
                // Log BEFORE the original runs: the creature may die and be torn down inside it, so nothing of a_this is touched afterwards.
                if (dmg != a_damage && s_n.fetch_add(1) < 250) {
                    const char* tn = a_this->GetName();
                    SKSE::log::info("Shot: '{}' ammo {}{} -> {} profile '{}': x{:.2f} ({:.1f} -> {:.1f})", wn ? wn : "?", an ? an : "(unknown)", silver ? " [silver]" : "",
                        tn ? tn : "?", pn ? pn : "?", factor, a_damage, dmg);
                }
                // Watch: when a hit is cut to (almost) nothing, read the creature's health on the game thread for ~2 s after it.
                // Shows whether it still dies at once (second hit from another mod) or slowly (damage over time).
                static std::atomic<int> s_watch{ 0 };
                if (dmg != a_damage && factor <= 0.05f && s_watch.fetch_add(1) < 12) {
                    const RE::FormID id   = a_this->GetFormID();
                    auto             done = std::make_shared<std::atomic<bool>>(false);
                    std::thread([id, done]() {
                        for (int i = 1; i <= 14 && !done->load(); ++i) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(150));
                            SKSE::GetTaskInterface()->AddTask([id, i, done]() {
                                if (done->load()) return;
                                auto* a = RE::TESForm::LookupByID<RE::Actor>(id);
                                if (!a || a->IsDeleted() || !a->Is3DLoaded()) { done->store(true); return; }
                                // A dying or dead creature has no AI process left: reading its values crashes. Look at the life state only.
                                if (static_cast<int>(a->actorState1.lifeState) != 0) {
                                    SKSE::log::info("Watch +{}ms: dying/dead", i * 150);
                                    done->store(true);
                                    return;
                                }
                                SKSE::log::info("Watch +{}ms: health {:.0f}", i * 150, a->GetActorValue(RE::ActorValue::kHealth));
                            });
                        }
                    }).detach();
                }
                t_inHealth = true;
                _orig(a_this, a_attacker, dmg);
                t_inHealth = false;
            }
            static inline REL::Relocation<decltype(Fn)> _orig;
        };

        // Diagnostic: every hit the player makes on an actor, with the reason it was (or was not) looked at.
        void Trace(int a_route, const char* a_why, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep)
        {
            static std::atomic<int> s_n{ 0 };
            if (!a_tgt) return;
            if (a_src && !a_src->IsPlayerRef()) return;  // NPC-on-X hits are not interesting; a NULL attacker is
            if (s_n.fetch_add(1) >= 200) return;
            const char* tn = a_tgt->GetName();
            const char* wn = (a_wep && a_wep->object) ? a_wep->object->GetName() : nullptr;
            auto proj = a_hit ? a_hit->sourceRef.get() : RE::NiPointer<RE::TESObjectREFR>{};
            SKSE::log::info("Trace: route {} attacker {} | {} | target '{}' | weapon '{}' | projectileRef {} | total {:.1f}", a_route, a_src ? "player" : "NULL", a_why, tn ? tn : "?", wn ? wn : "(none)", proj ? "set" : "empty", a_hit ? a_hit->totalDamage : 0.0f);
        }

        void Adjust(int a_route, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep)
        {
            if (!g_ready.load(std::memory_order_relaxed) || !a_hit || !a_tgt) return;
            auto* target = a_tgt->As<RE::Actor>();
            if (!target) return;
            const Profile* prof = ProfileForActor(target);  // null for player / unmanaged
            if (!prof) { Trace(a_route, "target has NO profile", a_hit, a_src, a_tgt, a_wep); return; }
            Trace(a_route, "seen", a_hit, a_src, a_tgt, a_wep);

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
            if (ranged) return;  // arrows and bolts are scaled in HealthHook (the hit data does not decide their damage)
            if (weapon && !ranged && !weapon->IsMelee()) return;

            const WeaponType* wt = unarmed ? FindWeaponType("unarmed") : ClassifyWeapon(weapon);
            // Ranged: the arrow decides. For the player we read the loaded ammo: a plain arrow follows the normal-weapon
            // rule, a silver arrow passes through and gets the silver bonus. If the ammo is unknown (e.g. an NPC archer),
            // only the pierce resist applies.
            // Best source: the projectile that is hitting (it remembers its own ammo). Fallback: the player's worn ammo.
            const RE::TESAmmo* ammo = nullptr;
            const char*        ammoFrom = "none";
            if (ranged) {
                if (auto ref = a_hit->sourceRef.get(); ref && ref->Is(RE::FormType::ProjectileArrow)) {
                    ammo = static_cast<RE::ArrowProjectile*>(ref.get())->GetProjectileRuntimeData().ammoSource;
                    if (ammo) ammoFrom = "projectile";
                }
                if (!ammo && a_src && a_src->IsPlayerRef()) {
                    ammo = LoadedAmmo(a_src->As<RE::Actor>());
                    if (ammo) ammoFrom = "inventory";
                }
            }
            static const bool s_silverBow = std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\SilverBowRule.txt");
            const bool silver = (ranged && !s_silverBow) ? (ammo && IsSilverAmmo(ammo)) : (weapon && IsSilverWeapon(weapon));
            const bool skipNormal = false;  // unknown ammo counts as a plain arrow
            const bool ench   = weapon && (a_wep->IsEnchanted() || weapon->formEnchanting != nullptr);
            const float f = ComputeFactor(*prof, wt, silver, ench, skipNormal);
            if (std::fabs(f - 1.0f) < 0.001f) {
                static std::atomic<int> s_noScale{ 0 };
                if (ranged && s_noScale.fetch_add(1) < 60) {
                    const char* tn = target->GetName();
                    SKSE::log::info("NoScale: ranged '{}' ammo {} (from {}) -> {} profile '{}' factor 1.00", weapon->GetName(), ammo && ammo->GetName() ? ammo->GetName() : "?", ammoFrom, tn ? tn : "?", prof->name);
                }
                return;
            }

            g_lastScaledTarget = target->GetFormID();
            g_lastScaledTime   = GetTickCount64();
            const float before = a_hit->totalDamage;
            a_hit->totalDamage    *= f;
            a_hit->physicalDamage *= f;

            if (g_logged.load() < kMaxLog) {
                ++g_logged;
                const char* an = a_src ? a_src->GetName() : nullptr;
                const char* wn = weapon ? weapon->GetName() : "(fists)";
                const char* tn = target->GetName();
                const char* amn = ammo ? ammo->GetName() : nullptr;
                SKSE::log::info("Damage: {} '{}' [{}{}{}{}{}] -> {} profile '{}': x{:.2f} ({:.1f} -> {:.1f})",
                    an ? an : "?", wn ? wn : "?", wt ? wt->name : "?", ranged ? ", ranged" : "", ammo ? (std::string(", ammo ") + (amn ? amn : "?") + " via " + ammoFrom).c_str() : "", silver ? ", silver" : "", ench ? ", enchanted" : "",
                    tn ? tn : "?", prof->name, f, before, a_hit->totalDamage);
            }
        }

        struct Hooks
        {
            static void Pop1(RE::HitData* a_this, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, bool a_off)
            {
                _Pop1(a_this, a_src, a_tgt, a_wep, a_off);
                Adjust(1, a_this, a_src, a_tgt, a_wep);
            }
            static void Pop2(RE::HitData* a_this, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, bool a_off)
            {
                _Pop2(a_this, a_src, a_tgt, a_wep, a_off);
                Adjust(2, a_this, a_src, a_tgt, a_wep);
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

    namespace
    {
        template <class V>
        void InstallVfunc(V& a_vtbl)
        {
            if constexpr (requires { a_vtbl.write_vfunc(0x104, HealthHook::Fn); }) {
                HealthHook::_orig = a_vtbl.write_vfunc(0x104, HealthHook::Fn);
                SKSE::log::info("HealthProbe: installed on Character::HandleHealthDamage");
            } else {
                SKSE::log::info("HealthProbe: not available in this build");
            }
        }

        void InstallHealthProbe()
        {
            if (REL::Module::IsVR()) { SKSE::log::info("HealthProbe: skipped (VR)"); return; }
            REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Character[0] };
            InstallVfunc(vtbl);
        }
    }

    void InstallHealthDeltaProbe(RE::Actor* a_actor)
    {
        if (g_modInstalled.load() || !a_actor || a_actor->IsPlayerRef() || REL::Module::IsVR()) return;
        if (a_actor->GetFormType() != RE::FormType::ActorCharacter) return;
        if (g_modInstalled.exchange(true)) return;
        // Same accessor Apply.cpp uses (it works there); a plain static_cast gave the wrong sub-object and crashed in v0.14.0.
        auto* avo = a_actor->AsActorValueOwner();
        const auto off = avo ? reinterpret_cast<std::uintptr_t>(avo) - reinterpret_cast<std::uintptr_t>(a_actor) : 0;
        if (off < 0x80 || off > 0xE0) { SKSE::log::error("HealthDelta probe: unexpected ActorValueOwner offset 0x{:X}, skipped", off); return; }
        g_avoOffset = off;
        auto* slot = *reinterpret_cast<std::uintptr_t**>(avo) + 6;   // vfunc 06 = ModActorValue
        g_modOrig  = reinterpret_cast<ModFn>(*slot);
        const std::uintptr_t fn = reinterpret_cast<std::uintptr_t>(&ModProbe);
        DWORD oldProt = 0;
        if (!VirtualProtect(slot, sizeof(fn), PAGE_READWRITE, &oldProt)) { SKSE::log::error("HealthDelta probe: cannot unprotect vtable, skipped"); g_modOrig = nullptr; return; }
        *slot = fn;
        VirtualProtect(slot, sizeof(fn), oldProt, &oldProt);
        SKSE::log::info("HealthDelta probe: installed on ModActorValue (original {})", Where(reinterpret_cast<void*>(g_modOrig)));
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
        InstallHealthProbe();
        return true;
    }

    void ApplyHitScaling(int a_route, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep)
    {
        Adjust(a_route, a_hit, a_src, a_tgt, a_wep);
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
