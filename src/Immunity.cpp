#include "Immunity.h"
#include "Apply.h"

namespace CreatureTraits
{
    namespace
    {
        std::atomic<bool> g_active{ false };
        std::atomic<int> g_logged{ 0 };
        constexpr int    kMaxLog = 60;

        // These helpers compile whichever way CommonLib spells a member, and say so at runtime if one is missing.
        template <class A>
        RE::EffectSetting* BaseOf(A* a_ae)
        {
            if constexpr (requires { a_ae->effect->baseEffect; }) {
                return a_ae->effect ? a_ae->effect->baseEffect : nullptr;
            } else if constexpr (requires { a_ae->GetBaseObject(); }) {
                return a_ae->GetBaseObject();
            } else {
                return nullptr;
            }
        }

        template <class A>
        bool DoDispel(A* a_ae)
        {
            if constexpr (requires { a_ae->Dispel(true); }) {
                a_ae->Dispel(true);
                return true;
            } else {
                return false;
            }
        }

        bool IsIllusion(const RE::EffectSetting* a_mgef)
        {
            return a_mgef && a_mgef->data.associatedSkill == RE::ActorValue::kIllusion;
        }

        bool IsImmune(const Profile* a_prof)
        {
            return a_prof && a_prof->value[kIllusion] && *a_prof->value[kIllusion] == 0;
        }
    }

    void DispelIllusionEffects(RE::Actor* a_actor)
    {
        if (!a_actor || !g_active.load()) return;
        auto* mt = static_cast<RE::MagicTarget*>(a_actor);
        auto* list = mt->GetActiveEffectList();
        if (!list) return;
        for (auto* ae : *list) {
            if (!ae) continue;
            auto* mgef = BaseOf(ae);
            if (!IsIllusion(mgef)) continue;
            const bool ok = DoDispel(ae);
            if (g_logged.load() < kMaxLog) {
                ++g_logged;
                const char* en = mgef->GetName();
                const char* an = a_actor->GetName();
                SKSE::log::info("Illusion: {} effect '{}' on '{}'", ok ? "dispelled" : "COULD NOT DISPEL (Dispel() not available)", en ? en : "?", an ? an : "?");
            }
        }
    }

    namespace
    {
        class MagicSink : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESMagicEffectApplyEvent* a_ev, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
            {
                if (!a_ev) return RE::BSEventNotifyControl::kContinue;
                auto* target = a_ev->target.get();
                if (!target || target->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
                auto* actor = target->As<RE::Actor>();
                if (!actor) return RE::BSEventNotifyControl::kContinue;
                auto* mgef = RE::TESForm::LookupByID<RE::EffectSetting>(a_ev->magicEffect);
                if (!IsIllusion(mgef)) return RE::BSEventNotifyControl::kContinue;
                if (!IsImmune(ProfileForActor(actor))) return RE::BSEventNotifyControl::kContinue;

                // Let the effect finish starting, then remove it on the main thread.
                const auto handle = actor->GetHandle();
                if (auto* t = SKSE::GetTaskInterface()) {
                    t->AddTask([handle] {
                        if (auto a = handle.get()) DispelIllusionEffects(a.get());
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
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESMagicEffectApplyEvent>(&g_sink);
            SKSE::log::info("Illusion guard: ACTIVE (creatures with illusion=0 shed illusion-school effects)");
        }
    }
}
