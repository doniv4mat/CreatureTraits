#include "WeaponDump.h"
#include "Traits.h"
#include "Apply.h"
#include "Weapons.h"
#include "DamageHook.h"
#include "RangedProbe.h"
#include "Immunity.h"

namespace
{
    void InitializeLogging()
    {
        auto path = SKSE::log::log_directory();
        if (!path) return;

        *path /= "CreatureTraits.log";
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
        auto logger = std::make_shared<spdlog::logger>("global log", std::move(sink));
        logger->set_level(spdlog::level::info);
        logger->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(logger));
        spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v");
    }

    bool g_dumped = false;

    // KID/SPID distribute keywords during data load, so by the time a save is
    // loaded (or a new game starts) the weapon keywords are final.
    void DumpOnce()
    {
        if (g_dumped) return;
        g_dumped = true;
        CreatureTraits::DumpWeapons();
        static CreatureTraits::Database db;
        if (CreatureTraits::LoadDatabase(db)) {
            SKSE::log::info("Data loaded OK, {} problem(s)", db.problems);
        }
        CreatureTraits::LoadWeaponData(db);
        CreatureTraits::DumpRaces(db);
        CreatureTraits::StartApplying(db);
        CreatureTraits::StartHitLog(db);
        CreatureTraits::StartIllusionGuard();
        CreatureTraits::EnableDamage(db);
    }

    void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        if (!a_msg) return;
        switch (a_msg->type) {
        case SKSE::MessagingInterface::kNewGame:
        case SKSE::MessagingInterface::kPostLoadGame:
            DumpOnce();
            break;
        default:
            break;
        }
    }
}

SKSEPluginInfo(
    .Version              = { 0, 10, 0, 0 },
    .Name                 = "CreatureTraits",
    .Author               = "doniv4mat",
    .RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    SKSE::Init(a_skse);
    InitializeLogging();
    SKSE::AllocTrampoline(256);
    SKSE::log::info("CreatureTraits v0.10.0 loading (resists + weapon damage + actor rules + sneak switch + illusion guard)");

    CreatureTraits::InstallDamageHooks();
    CreatureTraits::InstallRangedProbe();
    CreatureTraits::LogHitDataFields();

    if (auto* messaging = SKSE::GetMessagingInterface()) {
        messaging->RegisterListener(OnSKSEMessage);
    }
    return true;
}
