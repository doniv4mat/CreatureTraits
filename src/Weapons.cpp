#include <cctype>
#include "Weapons.h"
#include "WeaponDump.h"
#include "Apply.h"

namespace CreatureTraits
{
    namespace
    {
        const Database*       g_db = nullptr;
        std::size_t           g_lines = 0;
        constexpr std::size_t kMaxLines = 150;
        std::unordered_map<RE::FormID, const WeaponType*> g_cache;
        std::mutex            g_cacheMutex;

        std::string Lower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            return s;
        }

        const char* AnimName(RE::WEAPON_TYPE a_t)
        {
            switch (a_t) {
            case RE::WEAPON_TYPE::kHandToHandMelee: return "handtohandmelee";
            case RE::WEAPON_TYPE::kOneHandSword:    return "onehandsword";
            case RE::WEAPON_TYPE::kOneHandDagger:   return "onehanddagger";
            case RE::WEAPON_TYPE::kOneHandAxe:      return "onehandaxe";
            case RE::WEAPON_TYPE::kOneHandMace:     return "onehandmace";
            case RE::WEAPON_TYPE::kTwoHandSword:    return "twohandsword";
            case RE::WEAPON_TYPE::kTwoHandAxe:      return "twohandaxe";
            case RE::WEAPON_TYPE::kBow:             return "bow";
            case RE::WEAPON_TYPE::kStaff:           return "staff";
            case RE::WEAPON_TYPE::kCrossbow:        return "crossbow";
            default:                                return "unknown";
            }
        }

        std::string OverrideKey(const RE::TESObjectWEAP* w)
        {
            auto* file = w->GetFile(0);
            if (!file) return {};
            const std::uint32_t id    = w->GetFormID();
            const bool          light = (id >> 24) == 0xFE;
            const std::uint32_t local = light ? (id & 0xFFFu) : (id & 0xFFFFFFu);
            return Lower(std::string(file->GetFilename())) + "|" + std::format("{:06x}", local);
        }

        const WeaponType* TypeByName(const std::string& a_lower)
        {
            const auto it = g_db->weaponTypes.find(a_lower);
            return it == g_db->weaponTypes.end() ? nullptr : &it->second;
        }

        const WeaponType* Compute(const RE::TESObjectWEAP* w)
        {
            // 1) per-weapon override
            const auto key = OverrideKey(w);
            if (!key.empty()) {
                const auto it = g_db->weaponByKey.find(key);
                if (it != g_db->weaponByKey.end()) return TypeByName(it->second);
            }
            // 2) rules in priority order
            std::unordered_set<std::string> kws;
            for (std::uint32_t i = 0; i < w->numKeywords; ++i) {
                auto* k = w->keywords ? w->keywords[i] : nullptr;
                if (!k) continue;
                const char* e = k->GetFormEditorID();
                if (e && *e) kws.insert(Lower(e));
            }
            const char* nm = w->GetName();
            const std::string name = Lower(nm ? nm : "");
            const std::string anim = AnimName(w->weaponData.animationType.get());
            for (const auto& r : g_db->rules) {
                bool hit = false;
                switch (r.kind) {
                case Rule::Kind::Keyword:       hit = kws.contains(r.pattern); break;
                case Rule::Kind::NameIs:        hit = !name.empty() && name == r.pattern; break;
                case Rule::Kind::NameContains:  hit = !name.empty() && name.find(r.pattern) != std::string::npos; break;
                case Rule::Kind::AnimationType: hit = anim == r.pattern; break;
                }
                if (hit) return TypeByName(r.type);
            }
            return TypeByName("vanilla");
        }
    }

    void SetWeaponDatabase(const Database& a_db) { g_db = &a_db; }

    const WeaponType* ClassifyWeapon(const RE::TESObjectWEAP* a_weapon)
    {
        if (!a_weapon || !g_db) return nullptr;
        std::lock_guard lk(g_cacheMutex);
        const auto id = a_weapon->GetFormID();
        if (const auto it = g_cache.find(id); it != g_cache.end()) return it->second;
        const auto* t = Compute(a_weapon);
        g_cache[id] = t;
        return t;
    }

    const WeaponType* FindWeaponType(const std::string& a_lowerName)
    {
        if (!g_db) return nullptr;
        const auto it = g_db->weaponTypes.find(a_lowerName);
        return it == g_db->weaponTypes.end() ? nullptr : &it->second;
    }

    bool IsSilverWeapon(const RE::TESObjectWEAP* a_weapon)
    {
        return a_weapon && (a_weapon->HasKeywordString("WeapMaterialSilver") || a_weapon->HasKeywordString("OCF_MatContainsSilver"));
    }

    bool IsSilverAmmo(const RE::TESAmmo* a_ammo)
    {
        if (!a_ammo) return false;
        // Keyword access differs between CommonLib builds; use it when it exists, else fall back to the name.
        const auto byKeyword = [](const auto* a) -> int {
            if constexpr (requires { a->HasKeywordString("x"); })
                return (a->HasKeywordString("WeapMaterialSilver") || a->HasKeywordString("OCF_MatContainsSilver")) ? 1 : 0;
            else
                return -1;
        }(a_ammo);
        if (byKeyword == 1) return true;
        const char* nm = a_ammo->GetName();
        if (!nm) return false;
        std::string n = nm;
        for (auto& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return n.find("silver") != std::string::npos;
    }

    const RE::TESAmmo* LoadedAmmo(RE::Actor* a_actor)
    {
        if (!a_actor) return nullptr;
        static std::atomic<RE::FormID>        s_id{ 0 };
        static std::atomic<std::uint64_t>     s_when{ 0 };
        const std::uint64_t now = GetTickCount64();
        if (now - s_when.load() < 500) {
            const auto id = s_id.load();
            return id ? RE::TESForm::LookupByID<RE::TESAmmo>(id) : nullptr;
        }
        RE::FormID found = 0;
        auto       inv   = a_actor->GetInventory([](RE::TESBoundObject& a_obj) { return a_obj.Is(RE::FormType::Ammo); });
        for (auto& [obj, entry] : inv) {
            if (obj && entry.second && entry.second->IsWorn()) { found = obj->GetFormID(); break; }
        }
        s_id   = found;
        s_when = now;
        return found ? RE::TESForm::LookupByID<RE::TESAmmo>(found) : nullptr;
    }

    namespace
    {
        class HitSink : public RE::BSTEventSink<RE::TESHitEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_ev, RE::BSTEventSource<RE::TESHitEvent>*) override
            {
                if (!a_ev || g_lines >= kMaxLines || !g_db) return RE::BSEventNotifyControl::kContinue;
                auto* cause  = a_ev->cause.get();
                auto* target = a_ev->target.get();
                if (!cause || !target || !cause->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;

                std::string what = "other", cls = "-";
                if (auto* form = RE::TESForm::LookupByID(a_ev->source)) {
                    if (auto* w = form->As<RE::TESObjectWEAP>()) {
                        const char* nm = w->GetName();
                        what = std::string("weapon '") + (nm ? nm : "?") + "'" + (IsSilverWeapon(w) ? " [silver]" : "");
                        if (const auto* wt = ClassifyWeapon(w)) cls = std::format("{} {}/{}/{}", wt->name, wt->slash, wt->pierce, wt->blunt);
                        else cls = "UNCLASSIFIED";
                    } else if (auto* am = form->As<RE::TESAmmo>()) {
                        const char* nm = am->GetName();
                        what = std::string("AMMO '") + (nm ? nm : "?") + "'";
                        cls = "ammo";
                    } else if (auto* sp = form->As<RE::SpellItem>()) {
                        const char* nm = sp->GetName();
                        what = std::string("spell '") + (nm ? nm : "?") + "'";
                        cls = "spell";
                    }
                }
                if (what == "other" || cls == "spell") return RE::BSEventNotifyControl::kContinue;  // keep the log readable: weapons and ammo only
                if (a_ev->projectile) what += " (projectile)";
                const char* tn = target->GetName();
                std::string extra;
                if (auto* actor = target->As<RE::Actor>()) {
                    if (!ProfileForActor(actor)) {
                        auto* race = actor->GetRace();
                        auto* npc  = actor->GetActorBase();
                        const bool ghostKw = (race && race->HasKeywordString("ActorTypeGhost")) || (npc && npc->HasKeywordString("ActorTypeGhost"));
                        extra = std::format(" [UNMANAGED race {} ghostKeyword={}]", race && race->GetFormEditorID() ? race->GetFormEditorID() : "?", ghostKw ? "yes" : "no");
                    }
                }
                ++g_lines;
                SKSE::log::info("Hit: {} class [{}] -> {}{}{}{}{}{}", what, cls, tn ? tn : "?", extra,
                    a_ev->flags.any(RE::TESHitEvent::Flag::kPowerAttack) ? " POWER" : "",
                    a_ev->flags.any(RE::TESHitEvent::Flag::kSneakAttack) ? " SNEAK" : "",
                    a_ev->flags.any(RE::TESHitEvent::Flag::kBashAttack) ? " BASH" : "",
                    a_ev->flags.any(RE::TESHitEvent::Flag::kHitBlocked) ? " BLOCKED" : "");
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        HitSink g_sink;
    }

    namespace
    {
        // Log only: which creatures die, to line up with the Shot: lines.
        class DeathSink : public RE::BSTEventSink<RE::TESDeathEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_ev, RE::BSTEventSource<RE::TESDeathEvent>*) override
            {
                static int s_n = 0;
                if (!a_ev || !a_ev->dead || s_n >= 120) return RE::BSEventNotifyControl::kContinue;
                auto* killer = a_ev->actorKiller.get();
                if (!killer || !killer->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
                auto*       dying = a_ev->actorDying.get();
                const char* nm    = dying ? dying->GetName() : nullptr;
                ++s_n;
                SKSE::log::info("Died: {} (killed by player)", nm ? nm : "?");
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        DeathSink g_deathSink;
    }

    void StartHitLog(const Database& a_db)
    {
        g_db = &a_db;
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESHitEvent>(&g_sink);
            holder->AddEventSink<RE::TESDeathEvent>(&g_deathSink);
            SKSE::log::info("HitLog: listening for player hits (log only)");
        }
    }
}
