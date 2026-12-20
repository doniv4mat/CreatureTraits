#include "RangedProbe.h"
#include "DamageHook.h"

namespace CreatureTraits
{
    namespace
    {
        constexpr int kSlots = 6;
        std::uintptr_t g_rva[kSlots]{};

        template <int N>
        struct W
        {
            static void Fn(RE::HitData* a_this, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, bool a_off)
            {
                orig(a_this, a_src, a_tgt, a_wep, a_off);   // vanilla first
                ApplyHitScaling(10 + N, a_this, a_src, a_tgt, a_wep);  // then our scaling (bow / crossbow / unarmed)
            }
            static inline REL::Relocation<decltype(Fn)> orig;
        };

        template <int N>
        void InstallSlot(std::uintptr_t a_site)
        {
            W<N>::orig = SKSE::GetTrampoline().write_call<5>(a_site, W<N>::Fn);
        }

        void InstallAt(int a_slot, std::uintptr_t a_site)
        {
            switch (a_slot) {
            case 0: InstallSlot<0>(a_site); break;
            case 1: InstallSlot<1>(a_site); break;
            case 2: InstallSlot<2>(a_site); break;
            case 3: InstallSlot<3>(a_site); break;
            case 4: InstallSlot<4>(a_site); break;
            case 5: InstallSlot<5>(a_site); break;
            default: break;
            }
        }
    }

    void InstallRangedProbe()
    {
        if (std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\NoProbe.txt") ||
            std::filesystem::exists("Data\\SKSE\\Plugins\\CreatureTraits\\Disabled.txt")) {
            SKSE::log::info("ExtraHitRoutes: NoProbe.txt/Disabled.txt found, skipped");
            return;
        }

        REL::Relocation<std::uintptr_t> populate{ RELOCATION_ID(42832, 44001) };
        const std::uintptr_t target = populate.address();
        const std::uintptr_t base   = REL::Module::get().base();
        const auto&          seg    = REL::Module::get().segment(REL::Segment::textx);
        const auto*          code   = reinterpret_cast<const std::uint8_t*>(seg.address());
        const std::size_t    size   = seg.size();

        std::vector<std::uintptr_t> found;
        for (std::size_t i = 0; i + 5 <= size; ++i) {
            if (code[i] != 0xE8) continue;
            std::int32_t rel;
            std::memcpy(&rel, code + i + 1, sizeof(rel));
            const std::uintptr_t site = seg.address() + i;
            if (site + 5 + static_cast<std::intptr_t>(rel) == target) found.push_back(site);
        }
        SKSE::log::info("ExtraHitRoutes: scanned {} MB of code, {} further call(s) to HitData::Populate", size >> 20, found.size());

        int n = 0;
        for (const auto site : found) {
            if (n >= kSlots) { SKSE::log::info("ExtraHitRoutes: more sites than the {} slots, rest ignored", kSlots); break; }
            g_rva[n] = site - base;
            InstallAt(n, site);
            SKSE::log::info("ExtraHitRoutes: hook #{} installed at RVA 0x{:X}", n, g_rva[n]);
            ++n;
        }
    }
}
