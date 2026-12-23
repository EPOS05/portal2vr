// The player's saved games, for the LOAD GAME screen of the VR pause menu. Plain file access, no engine calls.
//
// Adapted from Portal 2 VR Enriched (https://github.com/oxenar7/portal2-vr-enriched, GPL v3): vr_menu_data.h
// (save header and folder layout) and game_profile.h (which maps belong to which chapter).
#pragma once
#include <string>
#include <vector>

namespace menu {

struct SaveEntry
{
    std::string name;       // file name without ".sav", as the "load" command takes it
    std::string title;      // chapter name, or the map name for maps outside the campaign
    std::string detail;     // date and time, "auto" for autosaves
    std::string picture;    // the screenshot the game keeps next to the save (.tga), empty if there is none
};

// Only names the console takes as one plain word are ever put into a command.
bool safeSaveName(const std::string& name);

// The map a .sav file was made on, lower case. Empty if `bytes` is not the start of a save file.
std::string saveMapName(const std::string& bytes);

std::string saveTitle(const std::string& map);

// The story chapters, counted from 0.
int chapterCount();
std::string chapterName(int chapter);
std::string chapterFirstMap(int chapter);

// How many chapters NEW GAME offers: the furthest one reached, going by sv_unlockedchapters in `configPath`
// (portal2/cfg/config.cfg) and by the saved games under `saveDir`. At least 1.
int unlockedChapters(const std::string& configPath, const std::string& saveDir);

// Newest first, from the folder under `saveDir` (e.g. "portal2/SAVE") that was saved in last.
std::vector<SaveEntry> listSaves(const std::string& saveDir);

} // namespace menu
