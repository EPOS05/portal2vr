// Adapted from Portal 2 VR Enriched (https://github.com/oxenar7/portal2-vr-enriched, GPL v3), see save_list.h.
#include "save_list.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace menu {

namespace {

struct Chapter
{
    const char* title;
    const char* maps;       // separated by spaces
};

const Chapter kChapters[] = {
    { "The Courtesy Call", "sp_a1_intro1 sp_a1_intro2 sp_a1_intro3 sp_a1_intro4 sp_a1_intro5 sp_a1_intro6 sp_a1_intro7 sp_a1_wakeup" },
    { "The Cold Boot", "sp_a2_intro sp_a2_laser_intro sp_a2_laser_stairs sp_a2_dual_lasers sp_a2_laser_over_goo sp_a2_catapult_intro "
                       "sp_a2_trust_fling sp_a2_pit_flings sp_a2_fizzler_intro" },
    { "The Return", "sp_a2_sphere_peek sp_a2_ricochet sp_a2_bridge_intro sp_a2_bridge_the_gap sp_a2_turret_intro "
                    "sp_a2_laser_relays sp_a2_turret_blocker sp_a2_laser_vs_turret sp_a2_pull_the_rug" },
    { "The Surprise", "sp_a2_column_blocker sp_a2_laser_chaining sp_a2_triple_laser sp_a2_bts1 sp_a2_bts2" },
    { "The Escape", "sp_a2_bts3 sp_a2_bts4 sp_a2_bts5 sp_a2_bts6 sp_a2_core" },
    { "The Fall", "sp_a3_00 sp_a3_01 sp_a3_03 sp_a3_jump_intro sp_a3_bomb_flings sp_a3_crazy_box sp_a3_transition01" },
    { "The Reunion", "sp_a3_speed_ramp sp_a3_speed_flings sp_a3_portal_intro sp_a3_end" },
    { "The Itch", "sp_a4_intro sp_a4_tb_intro sp_a4_tb_trust_drop sp_a4_tb_wall_button sp_a4_tb_polarity sp_a4_tb_catch "
                  "sp_a4_stop_the_box sp_a4_laser_catapult sp_a4_laser_platform sp_a4_speed_tb_catch sp_a4_jump_polarity" },
    { "The Part Where...", "sp_a4_finale1 sp_a4_finale2 sp_a4_finale3 sp_a4_finale4" },
};

struct Found
{
    fs::file_time_type time;
    SaveEntry entry;
};

std::string formatTime(fs::file_time_type time)
{
    using namespace std::chrono;
    const auto system = time_point_cast<system_clock::duration>(time - fs::file_time_type::clock::now() + system_clock::now());
    const std::time_t t = system_clock::to_time_t(system);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &t) != 0) return {};
#else
    if (!localtime_r(&t, &local)) return {};
#endif
    char text[32];
    return std::strftime(text, sizeof(text), "%d-%m-%Y  %H:%M", &local) ? text : "";
}

std::vector<Found> savesIn(const fs::path& folder)
{
    std::vector<Found> found;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code fileError;
        if (!it->is_regular_file(fileError)) continue;
        const fs::path& path = it->path();
        std::string name;
        try
        {
            if (path.extension().string() != ".sav") continue;
            name = path.stem().string();
        }
        catch (...) { continue; }       // a name the code page cannot hold
        if (!safeSaveName(name)) continue;

        std::ifstream in(path, std::ios::binary);
        std::string bytes(8192, '\0');
        in.read(&bytes[0], (std::streamsize)bytes.size());
        bytes.resize((size_t)in.gcount());
        const std::string map = saveMapName(bytes);
        if (map.empty()) continue;

        const fs::file_time_type time = it->last_write_time(fileError);
        if (fileError) continue;
        SaveEntry e;
        e.name = name;
        e.title = saveTitle(map);
        e.detail = formatTime(time);
        if (name.find("autosave") != std::string::npos) e.detail = "auto  " + e.detail;
        fs::path shot = path;
        shot.replace_extension(".tga");
        std::error_code shotError;
        if (fs::is_regular_file(shot, shotError)) e.picture = shot.string();
        found.push_back({ time, e });
    }
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.time > b.time; });
    return found;
}

} // namespace

bool safeSaveName(const std::string& name)
{
    return !name.empty() && name.size() <= 48 && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-';
    });
}

// "JSAV", version, header size, token count, token bytes; then the token table and the game header, which has the
// map name at +12.
std::string saveMapName(const std::string& bytes)
{
    if (bytes.size() < 20 || bytes.compare(0, 4, "JSAV") != 0) return {};
    uint32_t tokenBytes = 0;
    std::memcpy(&tokenBytes, bytes.data() + 16, 4);
    if (tokenBytes > (1u << 20)) return {};
    const size_t header = 20 + (size_t)tokenBytes;
    if (bytes.size() < header + 12 + 32) return {};
    std::string map;
    for (size_t i = header + 12; i < header + 12 + 32 && bytes[i]; ++i)
    {
        const unsigned char c = (unsigned char)bytes[i];
        if (!std::isalnum(c) && c != '_' && c != '-') return {};
        map += (char)std::tolower(c);
    }
    return map;
}

std::string saveTitle(const std::string& map)
{
    const std::string needle = " " + map + " ";
    for (const Chapter& chapter : kChapters)
        if ((" " + std::string(chapter.maps) + " ").find(needle) != std::string::npos)
            return chapter.title;
    return map;
}

int chapterCount() { return (int)(sizeof(kChapters) / sizeof(kChapters[0])); }

std::string chapterName(int chapter)
{
    return chapter >= 0 && chapter < chapterCount() ? kChapters[chapter].title : "";
}

std::string chapterFirstMap(int chapter)
{
    if (chapter < 0 || chapter >= chapterCount()) return {};
    const std::string maps = kChapters[chapter].maps;
    return maps.substr(0, maps.find(' '));
}

int unlockedChapters(const std::string& configPath, const std::string& saveDir)
{
    int best = 1;
    std::ifstream in(configPath);
    for (std::string line; std::getline(in, line);)
    {
        const size_t at = line.find("sv_unlockedchapters");
        if (at == std::string::npos) continue;
        const size_t digit = line.find_first_of("0123456789", at);
        if (digit != std::string::npos) best = std::max(best, line[digit] - '0');
    }
    for (const SaveEntry& save : listSaves(saveDir))
        for (int i = 0; i < chapterCount(); ++i)
            if (save.title == kChapters[i].title) best = std::max(best, i + 1);
    return std::min(best, chapterCount());
}

std::vector<SaveEntry> listSaves(const std::string& saveDir)
{
    std::vector<Found> best = savesIn(saveDir);
    std::error_code ec;
    for (fs::directory_iterator it(saveDir, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code dirError;
        if (!it->is_directory(dirError)) continue;
        std::vector<Found> saves = savesIn(it->path());
        if (!saves.empty() && (best.empty() || saves.front().time > best.front().time))
            best = std::move(saves);
    }
    std::vector<SaveEntry> out;
    for (Found& f : best) out.push_back(std::move(f.entry));
    return out;
}

} // namespace menu
