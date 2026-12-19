#include "Apply.h"
#include "WeaponDump.h"
#include <chrono>
#include <thread>

namespace CreatureTraits
{
    namespace
    {
        struct ResistMap { Trait trait; RE::ActorValue av; const char* name; };
        constexpr ResistMap kResists[] = {
            { kFire,    RE::ActorValue::kResistFire,    "fire"    },
            { kFrost,   RE::ActorValue::kResistFrost,   "frost"   },
            { kShock,   RE::ActorValue::kResistShock,   "shock"   },
            { kMagic,   RE::ActorValue::kResistMagic,   "magic"   },
            { kPoison,  RE::ActorValue::kPoisonResist,  "poison"  },
            { kDisease, RE::ActorValue::kResistDisease, "disease" },
        };

        std::string Lower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            return s;
        }

        const Database*                                          g_db = nullptr;
        std::unordered_map<RE::FormID, const Profile*>           g_raceProfile;  // managed races only
        std::size_t                                              g_logged = 0, g_applied = 0, g_touched = 0, g_drift = 0;
        std::unordered_map<RE::FormID, bool>                     g_seen;  // actors already set once this session
        constexpr std::size_t                                    kMaxLogLines = 150;

        void BuildRaceCache()
        {
            g_raceProfile.clear();
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!dh || !g_db) return;
            for (auto* race : dh->GetFormArray<RE::TESRace>()) {
                if (!race) continue;
                const char* eid = race->GetFormEditorID();
                if (!eid || !*eid) continue;
                const auto it = g_db->raceById.find(Lower(eid));
                if (it == g_db->raceById.end() || it->second.profile.empty()) continue;
                const auto pi = g_db->profileByName.find(Lower(it->second.profile));
                if (pi == g_db->profileByName.end()) continue;
                const Profile& p = g_db->profiles[pi->second];
                if (!p.managed) continue;
                g_raceProfile[race->GetFormID()] = &p;
            }
            SKSE::log::info("Apply: {} managed races ready", g_raceProfile.size());
        }

        void ApplyToActor(RE::Actor* a_actor)
        {
            if (!a_actor || a_actor->IsPlayerRef()) return;
            auto* race = a_actor->GetRace();
            if (!race) return;
            const auto it = g_raceProfile.find(race->GetFormID());
            if (it == g_raceProfile.end()) return;
            const Profile& prof = *it->second;

            const bool seenBefore = g_seen.contains(a_actor->GetFormID());
            g_seen[a_actor->GetFormID()] = true;
            ++g_touched;
            auto* owner = a_actor->AsActorValueOwner();
            if (!owner) return;
            for (const auto& r : kResists) {
                const auto& v = prof.value[r.trait];
                if (!v) continue;                                   // blank = leave vanilla
                const float target = static_cast<float>(*v);
                const float before = owner->GetActorValue(r.av);
                const float delta  = target - before;
                if (std::fabs(delta) < 0.5f) continue;              // already there
                owner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, r.av, delta);
                ++g_applied;
                if (seenBefore) ++g_drift;
                if (g_logged < kMaxLogLines) {
                    ++g_logged;
                    const char* nm = a_actor->GetName();
                    SKSE::log::info("Apply{}: {} [{:08X}] race {} profile '{}' {}: {} -> {} (now {})",
                        seenBefore ? " (CHANGED BY ANOTHER SOURCE, re-set)" : "", nm ? nm : "?", a_actor->GetFormID(), race->GetFormEditorID() ? race->GetFormEditorID() : "?", prof.name,
                        r.name, before, target, owner->GetActorValue(r.av));
                }
            }
        }

        class LoadSink : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_ev, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
            {
                if (a_ev && a_ev->loaded) {
                    if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_ev->formID)) ApplyToActor(actor);
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        LoadSink g_sink;

        void Sweep()
        {
            auto* pl = RE::ProcessLists::GetSingleton();
            auto* pc = RE::PlayerCharacter::GetSingleton();
            if (!pl || !pc || !pc->GetParentCell()) return;
            for (auto& h : pl->highActorHandles) {
                if (auto a = h.get()) ApplyToActor(a.get());
            }
        }

        // Another mod's ability can be added to an actor AFTER it loaded; a light sweep every
        // 2 seconds re-checks nearby actors (cheap, idempotent: only changes values that moved).
        void StartSweeper()
        {
            std::thread([] {
                while (true) {
                    std::this_thread::sleep_for(std::chrono::seconds(2));
                    if (auto* t = SKSE::GetTaskInterface()) t->AddTask([] { Sweep(); });
                }
            }).detach();
        }
    }

    const Profile* ProfileForActor(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef()) return nullptr;
        auto* race = a_actor->GetRace();
        if (!race) return nullptr;
        const auto it = g_raceProfile.find(race->GetFormID());
        return it == g_raceProfile.end() ? nullptr : it->second;
    }

    void StartApplying(const Database& a_db)
    {
        if (std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\Disabled.txt")) {
            SKSE::log::info("Apply: Disabled.txt found, resists NOT applied");
            return;
        }
        g_db = &a_db;
        BuildRaceCache();

        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESObjectLoadedEvent>(&g_sink);
            SKSE::log::info("Apply: listening for loaded actors");
        }

        // Actors already loaded when the first save finished loading.
        if (auto* pl = RE::ProcessLists::GetSingleton()) {
            for (auto& h : pl->highActorHandles) {
                if (auto a = h.get()) ApplyToActor(a.get());
            }
        }
        SKSE::log::info("Apply: initial sweep touched {} actors, changed {} values", g_touched, g_applied);
        StartSweeper();
    }
}
