#include "WeaponDump.h"
#include "Traits.h"

namespace CreatureTraits
{
    namespace
    {
        const std::filesystem::path kDir = "Data\\SKSE\\Plugins\\CreatureTraits";

        std::string Lower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            return s;
        }

        std::string Trim(const std::string& s)
        {
            const auto b = s.find_first_not_of(" \t\r\n");
            if (b == std::string::npos) return {};
            const auto e = s.find_last_not_of(" \t\r\n");
            return s.substr(b, e - b + 1);
        }

        // Minimal RFC-4180 CSV reader (quotes, doubled quotes, commas, newlines in quotes).
        bool ReadCsv(const std::filesystem::path& a_path, std::vector<std::vector<std::string>>& a_rows)
        {
            std::ifstream f(a_path, std::ios::binary);
            if (!f) return false;
            std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (data.size() >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF)
                data.erase(0, 3);

            std::vector<std::string> row;
            std::string              cell;
            bool                     quoted = false, any = false;
            for (std::size_t i = 0; i < data.size(); ++i) {
                const char c = data[i];
                if (quoted) {
                    if (c == '"') {
                        if (i + 1 < data.size() && data[i + 1] == '"') { cell += '"'; ++i; }
                        else quoted = false;
                    } else cell += c;
                } else if (c == '"') { quoted = true; any = true; }
                else if (c == ',') { row.push_back(cell); cell.clear(); any = true; }
                else if (c == '\n' || c == '\r') {
                    if (c == '\r' && i + 1 < data.size() && data[i + 1] == '\n') ++i;
                    if (any || !cell.empty() || !row.empty()) { row.push_back(cell); a_rows.push_back(std::move(row)); }
                    row.clear(); cell.clear(); any = false;
                } else { cell += c; any = true; }
            }
            if (any || !cell.empty() || !row.empty()) { row.push_back(cell); a_rows.push_back(std::move(row)); }
            return true;
        }

        std::string Csv(std::string_view a_s)
        {
            std::string out = "\"";
            for (char c : a_s) {
                if (c == '"') out += "\"\"";
                else if (c == '\n' || c == '\r') out += ' ';
                else out += c;
            }
            return out + '"';
        }

        struct Col { const char* header; Trait trait; int lo, hi; };
        constexpr Col kCols[] = {
            { "slash",   kSlash,   -100, 100 },  { "pierce",  kPierce,  -100, 100 },  { "blunt",   kBlunt,   -100, 100 },
            { "fire",    kFire,    -100, 100 }, { "frost",   kFrost,   -100, 100 }, { "shock",   kShock,   -100, 100 },
            { "magic",   kMagic,   -100, 100 }, { "poison",  kPoison,  -100, 100 }, { "disease", kDisease, -100, 100 },
            { "sneak",   kSneak,   0, 1 },      { "illusion",kIllusion,0, 1 },
            { "silver",  kSilver,  0, 100 },    { "sun",     kSun,     0, 100 },
            { "normal",  kNormal,  0, 100 },     { "enchspecial", kEnchSpecial, 0, 1 },
        };

        int Col_(const std::vector<std::string>& a_head, const std::string& a_name)
        {
            for (std::size_t i = 0; i < a_head.size(); ++i)
                if (Lower(Trim(a_head[i])) == a_name) return (int)i;
            return -1;
        }
    }

    bool LoadDatabase(Database& a_db)
    {
        // ---- Profiles.csv ----
        std::vector<std::vector<std::string>> rows;
        const auto pPath = kDir / "Profiles.csv";
        if (!ReadCsv(pPath, rows) || rows.empty()) {
            SKSE::log::error("Profiles.csv not found or empty: {}", pPath.string());
            return false;
        }
        const auto  head = rows[0];
        const int   cName = Col_(head, "profile"), cMan = Col_(head, "managed");
        if (cName < 0) { SKSE::log::error("Profiles.csv: no 'profile' column"); return false; }
        int colIdx[kTraitCount];
        for (const auto& c : kCols) {
            colIdx[c.trait] = Col_(head, c.header);
            if (colIdx[c.trait] < 0) SKSE::log::warn("Profiles.csv: column '{}' missing (treated as blank)", c.header);
        }

        for (std::size_t r = 1; r < rows.size(); ++r) {
            const auto& row = rows[r];
            if ((int)row.size() <= cName) continue;
            Profile p;
            p.name = Trim(row[cName]);
            if (p.name.empty()) continue;
            if (cMan >= 0 && (int)row.size() > cMan) {
                const auto m = Lower(Trim(row[cMan]));
                if (m == "no" || m == "0" || m == "false") p.managed = false;
                else if (!(m.empty() || m == "yes" || m == "1" || m == "true")) {
                    SKSE::log::warn("Profiles.csv line {}: '{}' managed='{}' not understood, using Yes", r + 1, p.name, m);
                }
            }
            for (const auto& c : kCols) {
                const int ci = colIdx[c.trait];
                if (ci < 0 || (int)row.size() <= ci) continue;
                const auto txt = Trim(row[ci]);
                if (txt.empty()) continue;
                if (c.trait == kEnchSpecial) {
                    const auto t = Lower(txt);
                    p.value[c.trait] = (t == "yes" || t == "1" || t == "true") ? 1 : 0;
                    continue;
                }
                int  v = 0;
                bool ok = true;
                try { std::size_t used = 0; v = std::stoi(txt, &used); ok = (used == txt.size()); }
                catch (...) { ok = false; }
                if (!ok) {
                    SKSE::log::warn("Profiles.csv line {}: '{}' {}='{}' is not a number, ignored", r + 1, p.name, c.header, txt);
                    ++a_db.problems; continue;
                }
                if (v < c.lo || v > c.hi) {
                    SKSE::log::warn("Profiles.csv line {}: '{}' {}={} outside {}..{}, ignored", r + 1, p.name, c.header, v, c.lo, c.hi);
                    ++a_db.problems; continue;
                }
                p.value[c.trait] = v;
            }
            const auto key = Lower(p.name);
            if (a_db.profileByName.contains(key)) {
                SKSE::log::warn("Profiles.csv line {}: duplicate profile '{}', ignored", r + 1, p.name);
                ++a_db.problems; continue;
            }
            a_db.profileByName[key] = a_db.profiles.size();
            a_db.profiles.push_back(std::move(p));
        }
        SKSE::log::info("Profiles.csv: {} profiles loaded", a_db.profiles.size());

        // ---- Races.csv ----
        rows.clear();
        const auto rPath = kDir / "Races.csv";
        if (!ReadCsv(rPath, rows) || rows.empty()) {
            SKSE::log::error("Races.csv not found or empty: {}", rPath.string());
            return false;
        }
        const auto rh = rows[0];
        const int  rId = Col_(rh, "raceeditorid"), rPl = Col_(rh, "plugin"), rPr = Col_(rh, "profile");
        if (rId < 0 || rPr < 0) { SKSE::log::error("Races.csv: needs raceEditorID and profile columns"); return false; }
        for (std::size_t r = 1; r < rows.size(); ++r) {
            const auto& row = rows[r];
            if ((int)row.size() <= std::max(rId, rPr)) continue;
            RaceEntry e;
            e.raceId  = Trim(row[rId]);
            e.plugin  = (rPl >= 0 && (int)row.size() > rPl) ? Trim(row[rPl]) : "";
            e.profile = Trim(row[rPr]);
            if (e.raceId.empty()) continue;
            if (!e.profile.empty() && !a_db.profileByName.contains(Lower(e.profile))) {
                SKSE::log::warn("Races.csv line {}: race '{}' uses unknown profile '{}'", r + 1, e.raceId, e.profile);
                ++a_db.problems;
            }
            a_db.raceById[Lower(e.raceId)] = std::move(e);
        }
        SKSE::log::info("Races.csv: {} races listed", a_db.raceById.size());

        // ---- ActorRules.csv (optional): kind,pattern,profile ----
        rows.clear();
        if (ReadCsv(kDir / "ActorRules.csv", rows)) {
            for (std::size_t r = 1; r < rows.size(); ++r) {
                const auto& row = rows[r];
                if (row.size() < 3) continue;
                ActorRule ar;
                const auto k = Lower(Trim(row[0]));
                if (k == "keyword") ar.kind = ActorRule::Kind::Keyword;
                else if (k == "namecontains") ar.kind = ActorRule::Kind::NameContains;
                else { SKSE::log::warn("ActorRules.csv line {}: unknown kind '{}', ignored", r + 1, k); ++a_db.problems; continue; }
                ar.pattern = Trim(row[1]);
                ar.profile = Trim(row[2]);
                if (ar.pattern.empty()) continue;
                if (!a_db.profileByName.contains(Lower(ar.profile))) {
                    SKSE::log::warn("ActorRules.csv line {}: unknown profile '{}', ignored", r + 1, ar.profile);
                    ++a_db.problems; continue;
                }
                a_db.actorRules.push_back(std::move(ar));
            }
        }
        SKSE::log::info("ActorRules.csv: {} rules", a_db.actorRules.size());
        return true;
    }

    bool LoadWeaponData(Database& a_db)
    {
        std::vector<std::vector<std::string>> rows;
        if (!ReadCsv(kDir / "WeaponTypes.csv", rows) || rows.empty()) {
            SKSE::log::error("WeaponTypes.csv not found or empty");
            return false;
        }
        for (std::size_t r = 1; r < rows.size(); ++r) {
            const auto& row = rows[r];
            if (row.size() < 4) continue;
            WeaponType wt;
            wt.name = Trim(row[0]);
            if (wt.name.empty()) continue;
            try { wt.slash = std::stoi(Trim(row[1])); wt.pierce = std::stoi(Trim(row[2])); wt.blunt = std::stoi(Trim(row[3])); }
            catch (...) { SKSE::log::warn("WeaponTypes.csv line {}: bad numbers for '{}', ignored", r + 1, wt.name); ++a_db.problems; continue; }
            const int sum = wt.slash + wt.pierce + wt.blunt;
            if (sum != 0 && sum != 100)
                SKSE::log::warn("WeaponTypes.csv: '{}' weights sum to {} (expected 100 or 0)", wt.name, sum);
            a_db.weaponTypes[Lower(wt.name)] = wt;
        }
        SKSE::log::info("WeaponTypes.csv: {} types", a_db.weaponTypes.size());

        // ---- Rules.csv: priority,kind,pattern,type ----
        rows.clear();
        if (!ReadCsv(kDir / "Rules.csv", rows) || rows.empty()) {
            SKSE::log::error("Rules.csv not found or empty");
            return false;
        }
        for (std::size_t r = 1; r < rows.size(); ++r) {
            const auto& row = rows[r];
            if (row.size() < 4) continue;
            Rule ru;
            try { ru.priority = std::stoi(Trim(row[0])); } catch (...) { continue; }
            const auto k = Lower(Trim(row[1]));
            if      (k == "keyword")      ru.kind = Rule::Kind::Keyword;
            else if (k == "nameis")       ru.kind = Rule::Kind::NameIs;
            else if (k == "namecontains") ru.kind = Rule::Kind::NameContains;
            else if (k == "animationtype") ru.kind = Rule::Kind::AnimationType;
            else { SKSE::log::warn("Rules.csv line {}: unknown kind '{}', ignored", r + 1, k); ++a_db.problems; continue; }
            ru.pattern = Lower(Trim(row[2]));
            ru.type    = Lower(Trim(row[3]));
            if (ru.pattern.empty()) continue;
            if (!a_db.weaponTypes.contains(ru.type)) {
                SKSE::log::warn("Rules.csv line {}: unknown weapon type '{}', ignored", r + 1, ru.type);
                ++a_db.problems; continue;
            }
            a_db.rules.push_back(std::move(ru));
        }
        std::stable_sort(a_db.rules.begin(), a_db.rules.end(), [](const Rule& x, const Rule& y) { return x.priority < y.priority; });
        SKSE::log::info("Rules.csv: {} rules", a_db.rules.size());

        // ---- WeaponOverrides.csv (optional): plugin,localFormID,type ----
        rows.clear();
        if (ReadCsv(kDir / "WeaponOverrides.csv", rows)) {
            for (std::size_t r = 1; r < rows.size(); ++r) {
                const auto& row = rows[r];
                if (row.size() < 3) continue;
                const auto type = Lower(Trim(row[2]));
                if (!a_db.weaponTypes.contains(type)) { SKSE::log::warn("WeaponOverrides.csv line {}: unknown type '{}'", r + 1, type); ++a_db.problems; continue; }
                a_db.weaponByKey[Lower(Trim(row[0])) + "|" + Lower(Trim(row[1]))] = type;
            }
        }
        SKSE::log::info("WeaponOverrides.csv: {} overrides", a_db.weaponByKey.size());
        return true;
    }

    void DumpRaces(const Database& a_db)
    {
        auto* dh  = RE::TESDataHandler::GetSingleton();
        auto  dir = SKSE::log::log_directory();
        if (!dh || !dir) return;

        const auto   path = *dir / "RaceDump.csv";
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) { SKSE::log::error("RaceDump: cannot write {}", path.string()); return; }
        f << "\xEF\xBB\xBF";
        f << "raceEditorID,plugin,localFormID,formID,displayName,keywords,status,profile\n";

        std::size_t total = 0, mapped = 0, unmanaged = 0, fresh = 0, bad = 0, noId = 0;
        for (auto* race : dh->GetFormArray<RE::TESRace>()) {
            if (!race) continue;
            ++total;
            const std::uint32_t id    = race->GetFormID();
            const bool          light = (id >> 24) == 0xFE;
            const std::uint32_t local = light ? (id & 0xFFFu) : (id & 0xFFFFFFu);

            std::string plugin;
            if (auto* file = race->GetFile(0)) plugin = file->GetFilename();

            const char* eid = race->GetFormEditorID();
            std::string editorId = eid ? eid : "";
            if (editorId.empty()) ++noId;

            std::string kws;
            for (std::uint32_t i = 0; i < race->numKeywords; ++i) {
                auto* k = race->keywords ? race->keywords[i] : nullptr;
                if (!k) continue;
                const char* e = k->GetFormEditorID();
                if (!e || !*e) continue;
                if (!kws.empty()) kws += ';';
                kws += e;
            }

            std::string status = "NEW", profile;
            if (!editorId.empty()) {
                const auto it = a_db.raceById.find(Lower(editorId));
                if (it != a_db.raceById.end() && !it->second.profile.empty()) {
                    profile = it->second.profile;
                    const auto pi = a_db.profileByName.find(Lower(profile));
                    if (pi == a_db.profileByName.end()) { status = "UNKNOWN PROFILE"; ++bad; }
                    else if (!a_db.profiles[pi->second].managed) { status = "not managed"; ++unmanaged; }
                    else { status = "mapped"; ++mapped; }
                } else ++fresh;
            } else ++fresh;

            const char* nm = race->GetName();
            f << Csv(editorId) << ',' << Csv(plugin) << ',' << std::format("{:06X}", local) << ','
              << std::format("{:08X}", id) << ',' << Csv(nm ? nm : "") << ',' << Csv(kws) << ','
              << status << ',' << Csv(profile) << '\n';
        }
        SKSE::log::info("RaceDump: {} races -> mapped {}, not managed {}, NEW (unassigned) {}, unknown profile {}, without editorID {} ({})",
            total, mapped, unmanaged, fresh, bad, noId, path.string());
    }
}
