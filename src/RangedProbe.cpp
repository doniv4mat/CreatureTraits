#include "RangedProbe.h"
#include "DamageHook.h"

namespace CreatureTraits::detail
{
    // Compile-time detection, so this builds whether or not a given HitData member exists in the CommonLib in use.
    template <class H> constexpr bool HasSneakBonus = requires(H h) { h.sneakAttackBonus; };
    template <class H> constexpr bool HasCritMult   = requires(H h) { h.criticalDamageMult; };
    template <class H> constexpr bool HasFlags      = requires(H h) { h.flags.underlying(); };
    template <class H> constexpr bool HasSneakFlag  = requires { H::Flag::kSneakAttack; };
    template <class H> constexpr bool HasStagger    = requires(H h) { h.stagger; };

    template <class E>
    int ToInt(E e)
    {
        if constexpr (requires { e.underlying(); }) return static_cast<int>(e.underlying());
        else return static_cast<int>(e);
    }

    template <class H>
    std::string Describe(H* h)
    {
        std::string s;
        if constexpr (HasSneakBonus<H>) s += std::format(" sneakAttackBonus={:.2f}", static_cast<float>(h->sneakAttackBonus));
        if constexpr (HasCritMult<H>)   s += std::format(" criticalDamageMult={:.2f}", static_cast<float>(h->criticalDamageMult));
        if constexpr (HasFlags<H>)      s += std::format(" flags=0x{:X}", static_cast<std::uint32_t>(h->flags.underlying()));
        if constexpr (HasSneakFlag<H> && HasFlags<H>) s += h->flags.any(H::Flag::kSneakAttack) ? " [SNEAK FLAG SET]" : " [sneak flag clear]";
        return s;
    }
}

namespace CreatureTraits
{
    namespace
    {
        constexpr int kSlots    = 6;
        constexpr int kMaxLines = 25;
        std::atomic<int> g_lines{ 0 };
        std::uintptr_t   g_rva[kSlots]{};

        void LogCall(int a_slot, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep)
        {
            if (!a_hit || !a_src || !a_src->IsPlayerRef()) return;   // only the player's own attacks
            if (g_lines.load() >= kMaxLines) return;
            ++g_lines;

            const char* tn = a_tgt ? a_tgt->GetName() : nullptr;
            std::string wdesc = "NO WEAPON (unarmed?)";
            if (a_wep && a_wep->object) {
                auto*       obj = a_wep->object;
                const char* wn  = obj->GetName();
                auto*       w   = obj->As<RE::TESObjectWEAP>();
                const char* kind = !w ? "not a weapon" : w->IsBow() ? "bow" : w->IsCrossbow() ? "crossbow" : w->IsMelee() ? "melee" : "other";
                wdesc = std::format("'{}' ({})", wn ? wn : "?", kind);
            }
            SKSE::log::info("Hit route: site#{} (RVA 0x{:X}) player hit '{}' with {}: total {:.1f} physical {:.1f}",
                a_slot, g_rva[a_slot], tn ? tn : "?", wdesc, a_hit->totalDamage, a_hit->physicalDamage);
        }

        template <int N>
        struct W
        {
            static void Fn(RE::HitData* a_this, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep, bool a_off)
            {
                orig(a_this, a_src, a_tgt, a_wep, a_off);   // vanilla first
                ApplyHitScaling(a_this, a_src, a_tgt, a_wep, [&] { orig(a_this, a_src, a_tgt, a_wep, a_off); });  // then our scaling (bow / crossbow / unarmed)
                LogCall(N, a_this, a_src, a_tgt, a_wep);
                ProbeHit("extra", a_this, a_src, a_tgt, a_wep);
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
            SKSE::log::info("Probe: NoProbe.txt/Disabled.txt found, probe skipped");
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
        SKSE::log::info("Probe: scanned {} MB of code, {} remaining call(s) to HitData::Populate (besides our 2 melee hooks)",
            size >> 20, found.size());

        int n = 0;
        for (const auto site : found) {
            if (n >= kSlots) { SKSE::log::info("Probe: more call sites exist than the {} slots, rest ignored", kSlots); break; }
            g_rva[n] = site - base;
            InstallAt(n, site);
            SKSE::log::info("Probe: wrapper #{} installed at RVA 0x{:X}", n, g_rva[n]);
            ++n;
        }
    }
}

namespace CreatureTraits
{
    void LogHitDataFields()
    {
        using H = RE::HitData;
        SKSE::log::info("Probe fields: HitData has sneakAttackBonus={} criticalDamageMult={} flags.underlying()={} Flag::kSneakAttack={} stagger={}",
            detail::HasSneakBonus<H>, detail::HasCritMult<H>, detail::HasFlags<H>, detail::HasSneakFlag<H>, detail::HasStagger<H>);
    }

    void ProbeHit(const char* a_site, RE::HitData* a_hit, RE::TESObjectREFR* a_src, RE::TESObjectREFR* a_tgt, RE::InventoryEntryData* a_wep)
    {
        static std::atomic<int> s_sneak{ 0 }, s_normal{ 0 };
        if (!a_hit || !a_src || !a_src->IsPlayerRef()) return;
        auto* actor = a_src->As<RE::Actor>();
        const bool sneaking = actor && actor->IsSneaking();
        if (sneaking ? s_sneak.load() >= 40 : s_normal.load() >= 15) return;
        ++(sneaking ? s_sneak : s_normal);

        const char* tn = a_tgt ? a_tgt->GetName() : nullptr;
        const char* wn = (a_wep && a_wep->object) ? a_wep->object->GetName() : "(fists)";
        SKSE::log::info("Probe hit [{}] {} '{}' -> '{}': total {:.1f} physical {:.1f}{}",
            a_site, sneaking ? "SNEAKING" : "standing", wn ? wn : "?", tn ? tn : "?",
            a_hit->totalDamage, a_hit->physicalDamage, detail::Describe(a_hit));
    }

}
