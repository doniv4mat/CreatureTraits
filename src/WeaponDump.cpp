#include "WeaponDump.h"

namespace CreatureTraits
{
    namespace
    {
        std::string Csv(std::string_view a_s)
        {
            std::string out = "\"";
            for (char c : a_s) {
                if (c == '"') out += "\"\"";
                else if (c == '\n' || c == '\r') out += ' ';
                else out += c;
            }
            out += '"';
            return out;
        }

        const char* AnimName(RE::WEAPON_TYPE a_t)
        {
            switch (a_t) {
            case RE::WEAPON_TYPE::kHandToHandMelee: return "HandToHandMelee";
            case RE::WEAPON_TYPE::kOneHandSword:    return "OneHandSword";
            case RE::WEAPON_TYPE::kOneHandDagger:   return "OneHandDagger";
            case RE::WEAPON_TYPE::kOneHandAxe:      return "OneHandAxe";
            case RE::WEAPON_TYPE::kOneHandMace:     return "OneHandMace";
            case RE::WEAPON_TYPE::kTwoHandSword:    return "TwoHandSword";
            case RE::WEAPON_TYPE::kTwoHandAxe:      return "TwoHandAxe";
            case RE::WEAPON_TYPE::kBow:             return "Bow";
            case RE::WEAPON_TYPE::kStaff:           return "Staff";
            case RE::WEAPON_TYPE::kCrossbow:        return "Crossbow";
            default:                                return "Unknown";
            }
        }
    }

    void DumpWeapons()
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        auto  dir = SKSE::log::log_directory();
        if (!dh || !dir) {
            SKSE::log::error("WeaponDump: no data handler or log directory");
            return;
        }

        const auto path = *dir / "WeaponDump.csv";
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) {
            SKSE::log::error("WeaponDump: cannot write {}", path.string());
            return;
        }

        f << "\xEF\xBB\xBF";  // UTF-8 BOM so Excel reads names correctly
        f << "plugin,localFormID,formID,name,animationType,damage,speed,reach,enchanted,keywords\n";

        std::size_t count = 0;
        for (auto* w : dh->GetFormArray<RE::TESObjectWEAP>()) {
            if (!w) continue;

            const std::uint32_t id    = w->GetFormID();
            const bool          light = (id >> 24) == 0xFE;
            const std::uint32_t local = light ? (id & 0xFFFu) : (id & 0xFFFFFFu);

            std::string plugin;
            if (auto* file = w->GetFile(0)) plugin = file->GetFilename();

            std::string kws;
            for (std::uint32_t i = 0; i < w->numKeywords; ++i) {
                auto* k = w->keywords ? w->keywords[i] : nullptr;
                if (!k) continue;
                const char* e = k->GetFormEditorID();
                if (!e || !*e) continue;
                if (!kws.empty()) kws += ';';
                kws += e;
            }

            const char* nm = w->GetName();
            f << Csv(plugin) << ','
              << std::format("{:06X}", local) << ','
              << std::format("{:08X}", id) << ','
              << Csv(nm ? nm : "") << ','
              << AnimName(w->weaponData.animationType.get()) << ','
              << w->attackDamage << ','
              << w->weaponData.speed << ','
              << w->weaponData.reach << ','
              << (w->formEnchanting ? 1 : 0) << ','
              << Csv(kws) << '\n';
            ++count;
        }

        SKSE::log::info("WeaponDump: wrote {} weapons to {}", count, path.string());
    }
}
