// The mod's log: p2vr_mod.log in the Portal 2 folder (the game's working folder).
// Errors and warnings only, plus one line per game run so it is clear which run they belong to. Nothing per frame.
#pragma once
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>

// modLog("menu", "menu video not available"). The file starts over once it is bigger than 512 KB.
inline void modLog(const char *tag, const std::string &text)
{
    static std::mutex mutex;
    const std::lock_guard<std::mutex> lock(mutex);

    std::error_code ec;
    const auto size = std::filesystem::file_size("p2vr_mod.log", ec);
    std::ofstream file("p2vr_mod.log", !ec && size > 512 * 1024 ? std::ios::trunc : std::ios::app);
    if (!file) return;

    const std::time_t now = std::time(nullptr);
    std::tm local = {};
    localtime_s(&local, &now);
    char time[32] = "";
    std::strftime(time, sizeof(time), "%Y-%m-%d %H:%M:%S", &local);
    file << time << " [" << tag << "] " << text << "\n";
}
