#include "Immunity.h"
#include "Apply.h"

namespace CreatureTraits
{
    namespace
    {
        std::atomic<bool> g_active{ false };
        std::atomic<int>  g_logged{ 0 };
        constexpr int     kMaxLog = 60;

        using Arch = RE::EffectSetting::Archetype;

        // Policy: undead etc. (illusion = 0) are immune to the mind effects: Calm/Pacify, Fear/Rout, Frenzy/Fury, Rally/Courage.
        // Built with requires so a missing enum name only drops that entry instead of breaking the build.
        template <class E> constexpr bool HasCalm   = requires { E::kCalm; };
        template <class E> constexpr bool HasFear   = requires { E::kDemoralize; };
        template <class E> constexpr bool HasFrenzy = requires { E::kFrenzy; };
        template <class E> constexpr bool HasRally  = requires { E::kRally; };

        template <class E>
        std::vector<E> MindArchetypes()
        {
            std::vector<E> v;
            if constexpr (HasCalm<E>)   v.push_back(E::kCalm);
            if constexpr (HasFear<E>)   v.push_back(E::kDemoralize);
            if constexpr (HasFrenzy<E>) v.push_back(E::kFrenzy);
            if constexpr (HasRally<E>)  v.push_back(E::kRally);
            return v;
        }

        template <class E>
        int ToInt(E e)
        {
            if constexpr (requires { e.underlying(); }) return static_cast<int>(e.underlying());
            else return static_cast<int>(e);
        }

        const std::vector<Arch>& Mind()
        {
            static const std::vector<Arch> v = MindArchetypes<Arch>();
            return v;
        }

        bool IsMindEffect(const RE::EffectSetting* a_mgef)
        {
            if (!a_mgef) return false;
            const int a = ToInt(a_mgef->data.archetype);
            for (auto m : Mind()) if (static_cast<int>(m) == a) return true;
            return false;
        }

        bool IsImmune(const Profile* a_prof)
        {
            return a_prof && a_prof->value[kIllusion] && *a_prof->value[kIllusion] == 0;
        }

        template <class MT>
        bool CallDispel(MT* a_mt, Arch a_type)
        {
            if constexpr (requires { a_mt->DispelEffectsWithArchetype(a_type, true); }) {
                a_mt->DispelEffectsWithArchetype(a_type, true);
                return true;
            } else {
                return false;
            }
        }

        // Faults are caught: the guard then switches itself off for the session instead of crashing the game.
        bool SafeDispel(RE::MagicTarget* a_mt, Arch a_type, bool& a_failed, bool& a_available)
        {
            a_failed = false;
            a_available = true;
            __try {
                a_available = CallDispel(a_mt, a_type);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                a_failed = true;
            }
            return !a_failed;
        }

        template <class A>
        bool CallReeval(A* a_actor)
        {
            if constexpr (requires { a_actor->EvaluatePackage(true, false); }) { a_actor->EvaluatePackage(true, false); return true; }
            else if constexpr (requires { a_actor->EvaluatePackage(); }) { a_actor->EvaluatePackage(); return true; }
            else return false;
        }

        // After a mind effect is removed, ask the creature to re-think what it is doing now. Fear in particular makes the
        // AI start fleeing, and that decision can outlast the effect itself.
        void SafeReeval(RE::Actor* a_actor)
        {
            __try {
                CallReeval(a_actor);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        }

        void DispelArchetypes(RE::Actor* a_actor, const std::vector<Arch>& a_types, const char* a_why, const char* a_effectName)
        {
            if (!a_actor || !g_active.load()) return;
            if (!a_actor->GetParentCell() || !a_actor->Is3DLoaded() || a_actor->IsDead()) return;   // fully in the world only
            auto* mt = static_cast<RE::MagicTarget*>(a_actor);
            for (auto t : a_types) {
                bool failed = false, available = true;
                SafeDispel(mt, t, failed, available);
                if (failed) {
                    g_active = false;
                    SKSE::log::error("Illusion guard: dispelling faulted, guard switched OFF for this session");
                    return;
                }
                if (!available) {
                    g_active = false;
                    SKSE::log::error("Illusion guard: DispelEffectsWithArchetype is not available in this CommonLib build, guard switched OFF");
                    return;
                }
            }
            if (a_effectName) SafeReeval(a_actor);   // event path only
            if (a_effectName && g_logged.load() < kMaxLog) {
                ++g_logged;
                const char* an = a_actor->GetName();
                SKSE::log::info("Illusion: {} '{}' removed from '{}'", a_why, a_effectName, an ? an : "?");
            }
        }
    }

    void DispelIllusionEffects(RE::Actor* a_actor)
    {
        // Sweep path: no effect known, so clear all four mind-effect families.
        DispelArchetypes(a_actor, Mind(), "sweep", nullptr);
    }

    namespace
    {
        // Spell-level removal. Your overhaul's Fear / Courage / Fury spells carry extra effects of other types
        // (Damage Magicka, Increase Damage, Damage Stamina) that the archetype sweep cannot see. Removing the whole
        // spell from the creature removes all of them.
        template <class MT, class S, class H>
        bool CallDispelSpell(MT* a_mt, S* a_spell, H& a_caster)
        {
            if constexpr (requires { a_mt->DispelEffect(a_spell, a_caster); }) { a_mt->DispelEffect(a_spell, a_caster); return true; }
            else return false;
        }

        bool SafeDispelSpell(RE::MagicTarget* a_mt, RE::SpellItem* a_spell, RE::ActorHandle& a_caster, bool& a_failed, bool& a_available)
        {
            a_failed = false;
            a_available = true;
            __try {
                a_available = CallDispelSpell(a_mt, a_spell, a_caster);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                a_failed = true;
            }
            return !a_failed;
        }

        bool SpellHasMindEffect(const RE::SpellItem* a_spell)
        {
            if (!a_spell) return false;
            for (auto* e : a_spell->effects) {
                if (e && IsMindEffect(e->baseEffect)) return true;
            }
            return false;
        }

        class SpellHitSink : public RE::BSTEventSink<RE::TESHitEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_ev, RE::BSTEventSource<RE::TESHitEvent>*) override
            {
                if (!a_ev || !g_active.load()) return RE::BSEventNotifyControl::kContinue;
                auto* target = a_ev->target.get();
                if (!target || target->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
                auto* actor = target->As<RE::Actor>();
                if (!actor || !IsImmune(ProfileForActor(actor))) return RE::BSEventNotifyControl::kContinue;
                auto* form = RE::TESForm::LookupByID(a_ev->source);
                auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
                if (!spell || !SpellHasMindEffect(spell)) return RE::BSEventNotifyControl::kContinue;

                auto* cause = a_ev->cause.get();
                auto* caster = cause ? cause->As<RE::Actor>() : nullptr;
                if (!caster) return RE::BSEventNotifyControl::kContinue;

                const auto targetH = actor->GetHandle();
                const auto casterH = caster->GetHandle();
                const auto spellID = spell->GetFormID();
                if (auto* t = SKSE::GetTaskInterface()) {
                    t->AddTask([targetH, casterH, spellID] {
                        if (!g_active.load()) return;
                        auto a = targetH.get();
                        auto* sp = RE::TESForm::LookupByID<RE::SpellItem>(spellID);
                        if (!a || !sp) return;
                        if (!a->GetParentCell() || !a->Is3DLoaded() || a->IsDead()) return;
                        auto ch = casterH;
                        bool failed = false, available = true;
                        SafeDispelSpell(static_cast<RE::MagicTarget*>(a.get()), sp, ch, failed, available);
                        if (failed || !available) {
                            SKSE::log::error("Illusion guard: spell-level removal {}, that part switched off", failed ? "faulted" : "is not available");
                            return;
                        }
                        SafeReeval(a.get());
                        static std::atomic<int> s_n{ 0 };
                        if (s_n.load() < 40) {
                            ++s_n;
                            const char* an = a->GetName();
                            const char* sn = sp->GetName();
                            SKSE::log::info("Illusion: whole spell '{}' removed from '{}'", sn ? sn : "?", an ? an : "?");
                        }
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        SpellHitSink g_spellSink;
    }

    namespace
    {
        class MagicSink : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESMagicEffectApplyEvent* a_ev, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
            {
                if (!a_ev || !g_active.load()) return RE::BSEventNotifyControl::kContinue;
                auto* target = a_ev->target.get();
                if (!target || target->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
                auto* actor = target->As<RE::Actor>();
                if (!actor) return RE::BSEventNotifyControl::kContinue;
                auto* mgef = RE::TESForm::LookupByID<RE::EffectSetting>(a_ev->magicEffect);
                if (!mgef) return RE::BSEventNotifyControl::kContinue;
                if (!IsImmune(ProfileForActor(actor))) return RE::BSEventNotifyControl::kContinue;
                if (!IsMindEffect(mgef)) {
                    static std::atomic<int> s_unhandled{ 0 };
                    if (mgef->data.associatedSkill == RE::ActorValue::kIllusion && s_unhandled.load() < 40) {
                        ++s_unhandled;
                        const char* an = actor->GetName();
                        SKSE::log::info("Illusion: NOT handled (not Calm/Fear/Frenzy/Rally type): effect '{}' archetype={} on '{}'",
                            mgef->GetName() ? mgef->GetName() : "?", ToInt(mgef->data.archetype), an ? an : "?");
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }

                // Let the effect finish starting, then remove it on the main thread.
                const auto handle = actor->GetHandle();
                const std::string name = mgef->GetName() ? mgef->GetName() : "?";
                const int arch = ToInt(mgef->data.archetype);
                if (auto* t = SKSE::GetTaskInterface()) {
                    t->AddTask([handle, name, arch] {
                        auto a = handle.get();
                        if (!a) return;
                        std::vector<Arch> one;
                        for (auto m : Mind()) if (static_cast<int>(m) == arch) one.push_back(m);
                        DispelArchetypes(a.get(), one, "event", name.c_str());
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        MagicSink g_sink;
    }

    void StartIllusionGuard()
    {
        if (std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\Disabled.txt") ||
            std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\NoIllusion.txt")) {
            SKSE::log::info("Illusion guard: Disabled.txt/NoIllusion.txt found, not active");
            return;
        }
        g_active = true;
        SKSE::log::info("Illusion guard: ACTIVE for Calm/Fear/Frenzy/Rally ({} archetypes known), creatures with illusion=0 shed them", Mind().size());
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESMagicEffectApplyEvent>(&g_sink);
            holder->AddEventSink<RE::TESHitEvent>(&g_spellSink);
        }
    }
}
