#include "SilverAmmo.h"
#include "Weapons.h"

namespace CreatureTraits
{
    namespace
    {
        constexpr RE::FormID kSilverAmmo = 0x0A00;
        constexpr RE::FormID kCrossbow   = 0x0A01;
        constexpr RE::FormID kSneakGate  = 0x0B01;
        constexpr auto       kPlugin     = "Creature_Traits.esp"sv;

        RE::BGSKeyword* Kw(RE::FormID a_local, bool a_log = false)
        {
            static std::unordered_map<RE::FormID, RE::BGSKeyword*> s_cache;
            if (const auto it = s_cache.find(a_local); it != s_cache.end() && it->second) return it->second;
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!dh) return nullptr;
            RE::BGSKeyword* kw = dh->LookupForm<RE::BGSKeyword>(a_local, kPlugin);
            if (!kw) {
                const char* want = a_local == kSilverAmmo ? "CT_SilverAmmo" : "CT_Crossbow";
                for (auto* k : dh->GetFormArray<RE::BGSKeyword>()) {
                    if (k && k->GetFormEditorID() && std::string_view(k->GetFormEditorID()) == want) { kw = k; break; }
                }
            }
            if (a_log) {
                const auto* mod = dh->LookupModByName(kPlugin);
                SKSE::log::info("Markers: plugin {} {}; keyword {:04X} {} {:08X}", kPlugin, mod ? "LOADED" : "NOT LOADED (old/missing/disabled in MO2?)",
                    a_local, kw ? "found" : "NOT found", kw ? kw->GetFormID() : 0u);
            }
            s_cache[a_local] = kw;
            return kw;
        }

        bool g_state[2] = { false, false };   // [0] silver ammo, [1] crossbow

        void Set(RE::FormID a_local, int a_slot, bool a_on)
        {
            auto* pc = RE::PlayerCharacter::GetSingleton();
            auto* kw = Kw(a_local);
            if (!pc || !kw) return;
            auto* base = pc->GetActorBase();
            if (!base) return;
            const bool has = base->HasKeyword(kw);
            if (a_on && !has) base->AddKeyword(kw);
            else if (!a_on && has) base->RemoveKeyword(kw);
            if (g_state[a_slot] != a_on) {
                g_state[a_slot] = a_on;
                SKSE::log::info("Markers: {} {}", a_slot == 0 ? "silver ammo" : "crossbow", a_on ? "ON" : "OFF");
            }
        }

        class EquipSink : public RE::BSTEventSink<RE::TESEquipEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_ev, RE::BSTEventSource<RE::TESEquipEvent>*) override
            {
                if (!a_ev || !a_ev->actor || !a_ev->actor->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
                auto* form = RE::TESForm::LookupByID(a_ev->baseObject);
                if (!form) return RE::BSEventNotifyControl::kContinue;
                if (auto* ammo = form->As<RE::TESAmmo>()) {
                    const bool silver = IsSilverAmmo(ammo);
                    if (a_ev->equipped) Set(kSilverAmmo, 0, silver);
                    else if (silver) Set(kSilverAmmo, 0, false);
                } else if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                    const bool xbow = weap->IsCrossbow();
                    if (a_ev->equipped) Set(kCrossbow, 1, xbow);
                    else if (xbow) Set(kCrossbow, 1, false);
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        EquipSink g_sink;

        void EnsureSneakGate()
        {
            auto* pc = RE::PlayerCharacter::GetSingleton();
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!pc || !dh) return;
            auto* perk = dh->LookupForm<RE::BGSPerk>(kSneakGate, kPlugin);
            static bool s_logged = false;
            if (!perk) {
                if (!s_logged) { s_logged = true; SKSE::log::warn("Markers: perk CT_SneakGate not found - sneak rule inactive (old plugin?)"); }
                return;
            }
            if (!pc->HasPerk(perk)) {
                pc->AddPerk(perk, 0);
                SKSE::log::info("Markers: added perk CT_SneakGate to the player (has it now: {})", pc->HasPerk(perk));
            } else if (!s_logged) {
                s_logged = true;
                SKSE::log::info("Markers: player already has CT_SneakGate");
            }
        }
    }

    void RefreshSilverAmmo()
    {
        auto* pc = RE::PlayerCharacter::GetSingleton();
        if (!pc) return;
        RE::FormID found = 0;
        auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.Is(RE::FormType::Ammo); });
        for (auto& [obj, entry] : inv) {
            if (obj && entry.second && entry.second->IsWorn()) { found = obj->GetFormID(); break; }
        }
        const auto* ammo = found ? RE::TESForm::LookupByID<RE::TESAmmo>(found) : nullptr;
        Set(kSilverAmmo, 0, ammo && IsSilverAmmo(ammo));

        bool xbow = false;
        for (const bool left : { false, true }) {
            auto* o = pc->GetEquippedObject(left);
            auto* w = o ? o->As<RE::TESObjectWEAP>() : nullptr;
            if (w && w->IsCrossbow()) xbow = true;
        }
        Set(kCrossbow, 1, xbow);
        EnsureSneakGate();
    }

    void StartSilverAmmo()
    {
        Kw(kSilverAmmo, true);
        Kw(kCrossbow, true);
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESEquipEvent>(&g_sink);
            SKSE::log::info("Markers: listening for ammo/weapon equip");
        }
        RefreshSilverAmmo();
    }
}
