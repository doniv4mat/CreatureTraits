#include "SilverAmmo.h"
#include "Weapons.h"

namespace CreatureTraits
{
    namespace
    {
        constexpr RE::FormID kLocalId = 0x0A00;
        constexpr auto       kPlugin  = "Creature_Traits.esp"sv;

        bool g_hasKw = false;

        RE::BGSKeyword* Kw()
        {
            auto* dh = RE::TESDataHandler::GetSingleton();
            return dh ? dh->LookupForm<RE::BGSKeyword>(kLocalId, kPlugin) : nullptr;
        }

        void Set(bool a_on)
        {
            auto* pc = RE::PlayerCharacter::GetSingleton();
            auto* kw = Kw();
            if (!pc || !kw) return;
            auto* base = pc->GetActorBase();
            if (!base) return;
            const bool has = base->HasKeyword(kw);
            if (a_on && !has) { base->AddKeyword(kw); }
            else if (!a_on && has) { base->RemoveKeyword(kw); }
            else return;
            if (g_hasKw != a_on) { g_hasKw = a_on; SKSE::log::info("SilverAmmo: marker {}", a_on ? "ON (silver ammo equipped)" : "OFF"); }
        }

        class EquipSink : public RE::BSTEventSink<RE::TESEquipEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_ev, RE::BSTEventSource<RE::TESEquipEvent>*) override
            {
                if (!a_ev || !a_ev->actor || !a_ev->actor->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
                auto* ammo = RE::TESForm::LookupByID<RE::TESAmmo>(a_ev->baseObject);
                if (!ammo) return RE::BSEventNotifyControl::kContinue;
                const bool silver = IsSilverAmmo(ammo);
                // equip any ammo -> marker follows it; unequip silver ammo -> off
                if (a_ev->equipped) Set(silver);
                else if (silver) Set(false);
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        EquipSink g_sink;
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
        Set(ammo && IsSilverAmmo(ammo));
    }

    void StartSilverAmmo()
    {
        if (!Kw()) {
            SKSE::log::warn("SilverAmmo: keyword CT_SilverAmmo not found in {} - silver ammo exemption inactive (old plugin?)", kPlugin);
            return;
        }
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESEquipEvent>(&g_sink);
            SKSE::log::info("SilverAmmo: listening for ammo equip");
        }
        RefreshSilverAmmo();
    }
}
