#include "Weapons.h"
#include "WeaponDump.h"

namespace CreatureTraits
{
    namespace
    {
        const Database*       g_db = nullptr;
        std::size_t           g_lines = 0;
        constexpr std::size_t kMaxLines = 300;

        std::string Lower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            return s;
        }

        std::string WeaponKey(const RE::TESObjectWEAP* w)
        {
            auto* file = w->GetFile(0);
            if (!file) return {};
            const std::uint32_t id    = w->GetFormID();
            const bool          light = (id >> 24) == 0xFE;
            const std::uint32_t local = light ? (id & 0xFFFu) : (id & 0xFFFFFFu);
            return Lower(std::string(file->GetFilename())) + "|" + std::format("{:06x}", local);
        }

        class HitSink : public RE::BSTEventSink<RE::TESHitEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_ev, RE::BSTEventSource<RE::TESHitEvent>*) override
            {
                if (!a_ev || g_lines >= kMaxLines || !g_db) return RE::BSEventNotifyControl::kContinue;
                auto* cause  = a_ev->cause.get();
                auto* target = a_ev->target.get();
                if (!cause || !target || !cause->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;

                std::string what = "other";
                std::string cls  = "-";
                if (auto* form = RE::TESForm::LookupByID(a_ev->source)) {
                    if (auto* w = form->As<RE::TESObjectWEAP>()) {
                        const auto key = WeaponKey(w);
                        const auto it  = g_db->weaponByKey.find(key);
                        const char* nm = w->GetName();
                        what = std::string("weapon '") + (nm ? nm : "?") + "'";
                        if (key.empty()) cls = "NOT CLASSIFIED (no source file: player-made or temporary form)";
                        else if (it == g_db->weaponByKey.end()) cls = "NOT CLASSIFIED (" + key + " not in Weapons.csv)";
                        else {
                            const auto& wt = g_db->weaponTypes.at(it->second);
                            cls = std::format("{} {}/{}/{}", wt.name, wt.slash, wt.pierce, wt.blunt);
                        }
                    } else if (form->As<RE::SpellItem>()) {
                        what = "spell";
                    }
                }
                if (a_ev->projectile) what += " (projectile)";

                std::string prof = "-";
                if (auto* actor = target->As<RE::Actor>()) {
                    if (auto* race = actor->GetRace()) {
                        const char* eid = race->GetFormEditorID();
                        if (eid) {
                            const auto it = g_db->raceById.find(Lower(eid));
                            if (it != g_db->raceById.end()) prof = it->second.profile.empty() ? "(unassigned)" : it->second.profile;
                            else prof = std::string("(race ") + eid + " not in Races.csv)";
                        }
                    }
                }
                const char* tn = target->GetName();
                ++g_lines;
                SKSE::log::info("Hit: {} class [{}] -> {} profile [{}]{}{}{}{}", what, cls, tn ? tn : "?", prof,
                    a_ev->flags.any(RE::TESHitEvent::Flag::kPowerAttack) ? " POWER" : "",
                    a_ev->flags.any(RE::TESHitEvent::Flag::kSneakAttack) ? " SNEAK" : "",
                    a_ev->flags.any(RE::TESHitEvent::Flag::kBashAttack) ? " BASH" : "",
                    a_ev->flags.any(RE::TESHitEvent::Flag::kHitBlocked) ? " BLOCKED" : "");
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        HitSink g_sink;
    }

    void StartHitLog(const Database& a_db)
    {
        g_db = &a_db;
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESHitEvent>(&g_sink);
            SKSE::log::info("HitLog: listening for player hits (log only, no damage change)");
        }
    }
}
