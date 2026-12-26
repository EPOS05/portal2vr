// Self-checks for the platform independent parts:
//   g++ -std=c++17 test_menu.cpp settings_panel.cpp save_list.cpp canvas.cpp config_patch.cpp -o test_menu && ./test_menu
#include "config_patch.h"
#include "settings_panel.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

struct Host : menu::SettingsHost
{
    std::map<std::string, double> v;
    std::string lastAction;
    double get(const std::string& k) override { return v.count(k) ? v[k] : 0; }
    void set(const std::string& k, double x) override { v[k] = x; }
    void action(const std::string& a) override { lastAction = a; }
    std::vector<menu::SaveEntry> list;
    std::vector<menu::SaveEntry> saves() override { return list; }
    int chapters = 1;
    int unlockedChapters() override { return chapters; }
};

static void click(menu::SettingsPanel& p, const menu::SettingsPanel::Hit& h)
{
    p.pointerMove(h.x + h.w / 2, h.y + h.h / 2);
    p.pointerDown();
    p.pointerUp();
}

// Moves onto row `r` and pulls the trigger.
static void clickRow(menu::SettingsPanel& p, int r)
{
    p.pointerMove(400, 176.f + r * 64 + 30);
    p.pointerDown();
    p.pointerUp();
}

static void pauseMenuTests()
{
    using Panel = menu::SettingsPanel;
    using Screen = Panel::Screen;
    using Cue = Panel::Cue;
    Host host;
    for (int i = 0; i < 9; ++i) host.list.push_back({ "save" + std::to_string(i), "The Cold Boot", "today" });
    Panel p(&host);
    p.openPauseMenu();
    p.update();
    CHECK(p.screen() == Screen::Home && p.takeCue() == Cue::Accept);
    CHECK(p.layer(Panel::kLayerRow0 + 6).visible && !p.layer(Panel::kLayerRow0 + 7).visible);
    CHECK(!p.layer(Panel::kLayerTabs).visible);
    CHECK(!p.back());                                                   // nothing above: the caller resumes

    p.pointerMove(400, 200);
    CHECK(p.takeCue() == Cue::Focus);
    p.pointerMove(405, 201);
    CHECK(p.takeCue() == Cue::None);                                    // same row: no second tick
    clickRow(p, 0);
    CHECK(host.lastAction == "resume");
    clickRow(p, 1);
    CHECK(host.lastAction == "save" && p.screen() == Screen::Home);
    clickRow(p, 3);
    CHECK(host.lastAction == "recenter" && p.screen() == Screen::Home);
    clickRow(p, 5);
    CHECK(host.lastAction == "classic");

    clickRow(p, 2);                                                     // load game: 6 saves and "older"
    CHECK(p.screen() == Screen::Load && p.pages()[0].items.size() == 7);
    clickRow(p, 0);
    CHECK(host.lastAction == "load:save0");
    clickRow(p, 6);
    CHECK(p.pages()[0].items.size() == 3);
    clickRow(p, 2);
    CHECK(host.lastAction == "load:save8");
    CHECK(p.back() && p.screen() == Screen::Load && p.pages()[0].items.size() == 7);
    CHECK(p.takeCue() == Cue::Back);
    CHECK(p.back() && p.screen() == Screen::Home);

    host.list.clear();
    clickRow(p, 2);
    CHECK(p.pages()[0].items.size() == 1);
    host.lastAction.clear();
    clickRow(p, 0);                                                     // "No saved games" is only text
    CHECK(host.lastAction.empty());
    p.update();
    CHECK(!p.layer(Panel::kLayerHotRow0).visible);
    p.back();

    clickRow(p, 4);                                                     // VR settings, then BACK returns here
    CHECK(p.screen() == Screen::Settings && p.pages().size() == 5);
    p.update();
    CHECK(p.layer(Panel::kLayerTabs).visible);
    host.lastAction.clear();
    for (auto& h : p.hits()) if (h.type == Panel::Hit::Close) { click(p, h); break; }
    CHECK(p.screen() == Screen::Home && host.lastAction.empty());

    clickRow(p, 6);                                                     // exit asks first
    CHECK(p.screen() == Screen::ConfirmExit && host.lastAction.empty());
    for (auto& h : p.hits()) if (h.type == Panel::Hit::Confirm) { click(p, h); break; }
    CHECK(host.lastAction == "exit");

    p.openSettings();                                                   // on its own, BACK closes the panel
    CHECK(p.screen() == Screen::Settings && !p.back());
    host.lastAction.clear();
    for (auto& h : p.hits()) if (h.type == Panel::Hit::Close) { click(p, h); break; }
    CHECK(host.lastAction == "close");
}

static void mainMenuTests()
{
    using Panel = menu::SettingsPanel;
    using Screen = Panel::Screen;
    Host host;
    for (int i = 0; i < 3; ++i) host.list.push_back({ "save" + std::to_string(i), "The Cold Boot", "today" });
    host.chapters = 9;
    Panel p(&host);
    p.openMainMenu();
    p.update();
    CHECK(p.screen() == Screen::Main && p.pages()[0].items.size() == 6);
    CHECK(!p.layer(Panel::kLayerTabs).visible && !p.back());
    clickRow(p, 0);
    CHECK(host.lastAction == "load:save0");                             // Continue = newest save

    clickRow(p, 1);                                                     // new game: 6 chapters and "more"
    CHECK(p.screen() == Screen::NewGame && p.pages()[0].items.size() == 7);
    clickRow(p, 0);
    CHECK(host.lastAction == "map:sp_a1_intro1");
    clickRow(p, 6);
    CHECK(p.pages()[0].items.size() == 3);
    clickRow(p, 2);
    CHECK(host.lastAction == "map:sp_a4_finale1");
    CHECK(p.back() && p.pages()[0].items.size() == 7);
    CHECK(p.back() && p.screen() == Screen::Main);

    clickRow(p, 3);                                                     // VR settings and BACK
    CHECK(p.screen() == Screen::Settings);
    p.update();
    CHECK(!p.hasPrevious() && !p.layer(Panel::kLayerPrevious).visible);   // nothing stands to the left
    CHECK(p.back() && p.screen() == Screen::Main);
    clickRow(p, 4);
    CHECK(host.lastAction == "classic");
    host.lastAction.clear();
    clickRow(p, 5);                                                     // quit asks first
    CHECK(p.screen() == Screen::ConfirmQuit && host.lastAction.empty());
    for (auto& h : p.hits()) if (h.type == Panel::Hit::Confirm) { click(p, h); break; }
    CHECK(host.lastAction == "quit");

    host.list.clear();
    host.chapters = 1;
    p.openMainMenu();
    CHECK(p.pages()[0].items.size() == 5);                              // nothing to continue
    clickRow(p, 0);
    CHECK(p.screen() == Screen::NewGame && p.pages()[0].items.size() == 1);
}

static void saveListTests()
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "p2vr_save_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "12345");
    auto write = [&](const char* name, const char* map) {
        std::string bytes(20 + 8 + 200, '\0');
        std::memcpy(&bytes[0], "JSAV", 4);
        bytes[16] = 8;                                      // token table size
        std::memcpy(&bytes[20 + 8 + 12], map, std::strlen(map));
        std::ofstream(dir / "12345" / name, std::ios::binary) << bytes;
    };
    write("autosave.sav", "sp_a2_intro");
    write("1700000000.sav", "my_workshop_map");
    write("bad name.sav", "sp_a1_intro1");
    std::ofstream(dir / "12345" / "broken.sav") << "not a save";
    const auto saves = menu::listSaves(dir.string());
    CHECK(saves.size() == 2);
    for (const auto& s : saves)
        CHECK(s.name == "autosave" ? s.title == "The Cold Boot" && s.detail.rfind("auto", 0) == 0
                                   : s.title == "my_workshop_map");
    CHECK(menu::listSaves((dir / "missing").string()).empty());
    CHECK(menu::unlockedChapters((dir / "missing").string(), dir.string()) == 2);        // a save in chapter 2
    std::ofstream(dir / "config.cfg") << "sv_unlockedchapters \"5\"\n";
    CHECK(menu::unlockedChapters((dir / "config.cfg").string(), dir.string()) == 5);
    CHECK(menu::unlockedChapters("", (dir / "missing").string()) == 1);
    CHECK(!menu::safeSaveName("a;quit") && !menu::safeSaveName(""));
    fs::remove_all(dir);
}

int main()
{
    // config patching
    std::string in = "TurnSpeed=0.15\r\nSnapTurning=false # comment stays\r\nVRScale=43.2 # scale\r\n";
    std::string out = menu::patchConfig(in, { { "SnapTurning", "true" }, { "TurnSpeed", "0.2" }, { "New", "1" } });
    CHECK(out == "TurnSpeed=0.2\r\nSnapTurning=true # comment stays\r\nVRScale=43.2 # scale\r\nNew=1\r\n");
    CHECK(menu::formatConfigNumber(1) == "1.0");
    CHECK(menu::formatConfigNumber(43.2) == "43.2");
    CHECK(menu::formatConfigNumber(0.15) == "0.15");
    CHECK(menu::formatConfigNumber(-0.00001) == "0.0");
    CHECK(menu::patchConfig("A=1\n", { { "A", "2" } }) == "A=2\n");
    CHECK(menu::patchConfig("", { { "A", "2" } }) == "A=2\n");

    // panel behaviour
    Host host;
    host.v["SnapTurnAngle"] = 45;
    host.v["TurnSpeed"] = 0.15;
    menu::SettingsPanel p(&host);
    using Panel = menu::SettingsPanel;
    // what the host would have to upload after an update(): layers whose picture changed
    auto changedLayers = [&] {
        std::vector<int> v;
        for (int frame = 0; frame < 16; ++frame) p.update();     // hidden pictures are drawn a few per frame
        for (int i = 0; i < Panel::kLayerCount; ++i)
        {
            if (p.layer(i).pixels) v.push_back(i);
            p.layer(i).pixels = false;
        }
        return v;
    };
    auto has = [](const std::vector<int>& v, int i) { return std::find(v.begin(), v.end(), i) != v.end(); };

    auto first = changedLayers();
    CHECK(has(first, Panel::kLayerBase) && has(first, Panel::kLayerTabs));      // everything is drawn the first time
    CHECK(p.layer(Panel::kLayerBase).visible && p.layer(Panel::kLayerRow0).visible);
    CHECK(!p.layer(Panel::kLayerRow0 + 7).visible);                             // page 0 has 7 rows
    CHECK(has(first, Panel::kLayerHotRow0 + 3) && has(first, Panel::kLayerHint0 + Panel::kMaxRows));   // pointed-at looks are ready before they are needed
    CHECK(changedLayers().empty());                                             // nothing changed -> nothing to upload

    // Pointing at things must never upload anything: it only shows and hides pictures that are already there.
    {
        const float y1 = p.layer(Panel::kLayerRow0 + 1).y;
        p.pointerMove(300, y1 + 20);
        CHECK(changedLayers().empty());
        CHECK(p.layer(Panel::kLayerHotRow0 + 1).visible && !p.layer(Panel::kLayerHotRow0).visible);
        CHECK(p.layer(Panel::kLayerHint0 + 1).visible && !p.layer(Panel::kLayerHint0 + Panel::kMaxRows).visible);
        {
            const auto& hot = p.layer(Panel::kLayerHotRow0 + 1);                // the dark bar sits on the hovered row
            CHECK(std::fabs(hot.y - y1) < 1.f && hot.w == Panel::kWidth);
        }
        p.pointerMove(305, y1 + 22);                                            // same row, pointer jitter
        CHECK(changedLayers().empty());
        p.pointerMove(300, y1 + 20 + 68);                                       // next row
        CHECK(changedLayers().empty());
        CHECK(p.layer(Panel::kLayerHotRow0 + 2).visible && !p.layer(Panel::kLayerHotRow0 + 1).visible);
        p.pointerLeave();
        CHECK(changedLayers().empty());
        CHECK(!p.layer(Panel::kLayerHotRow0 + 2).visible && p.layer(Panel::kLayerHint0 + Panel::kMaxRows).visible);

        // every tab and button too
        for (auto& h : p.hits())
        {
            p.pointerMove(h.x + h.w / 2, h.y + h.h / 2);
            CHECK(changedLayers().empty());
        }
        p.pointerLeave(); changedLayers();
    }

    // Layers never change size, whatever the pointer does, on any page (SteamVR shows a stale picture when they do).
    {
        std::vector<std::pair<int, int>> sizes;
        for (int pass = 0; pass < 2; ++pass)          // pass 0 draws every layer once, pass 1 must not resize any
        {
            if (pass == 1)
                for (int i = 0; i < Panel::kLayerCount; ++i) sizes.push_back({ p.layer(i).canvas.width(), p.layer(i).canvas.height() });
            for (int page = 0; page < 4; ++page)
            {
                p.setPage(page);
                changedLayers();
                for (auto& h : p.hits())
                {
                    p.pointerMove(h.x + h.w / 2, h.y + h.h / 2);
                    p.pointerDown();
                    changedLayers();
                    p.pointerUp();
                    changedLayers();
                }
                p.pointerLeave();
                changedLayers();
            }
        }
        for (int i = 0; i < Panel::kLayerCount; ++i)
            CHECK(sizes[i] == std::make_pair(p.layer(i).canvas.width(), p.layer(i).canvas.height()));
        p.setPage(0);
        host.v["SnapTurning"] = 0; host.v["SnapTurnAngle"] = 45; host.v["TurnSpeed"] = 0.15; host.v["6DOF"] = 0; host.v["LeftHanded"] = 0;
        p.invalidate();
        changedLayers();
    }

    const auto& hits = p.hits();
    auto find = [&](menu::SettingsPanel::Hit::Type t, int item, int sub = 0) -> menu::SettingsPanel::Hit {
        for (auto& h : p.hits()) if (h.type == t && h.item == item && h.sub == sub) return h;
        CHECK(false);
        return {};
    };
    (void)hits;

    changedLayers();
    click(p, find(menu::SettingsPanel::Hit::Toggle, 0));    // snap turning on
    CHECK(host.v["SnapTurning"] == 1.0);
    {
        auto ch = changedLayers();                          // a value change redraws its own row (idle + pointed-at), nothing else
        CHECK(has(ch, Panel::kLayerHotRow0 + 0) && !has(ch, Panel::kLayerRow0 + 0));     // the covered idle row waits
        CHECK(!has(ch, Panel::kLayerRow0 + 1) && !has(ch, Panel::kLayerHotRow0 + 1) && !has(ch, Panel::kLayerBase));
        p.pointerLeave();
        ch = changedLayers();                               // ... and is redrawn once when the pointer leaves
        CHECK(has(ch, Panel::kLayerRow0 + 0) && !has(ch, Panel::kLayerHotRow0 + 0));
    }
    click(p, find(menu::SettingsPanel::Hit::Toggle, 0));
    CHECK(host.v["SnapTurning"] == 0.0);

    p.pointerMove(find(menu::SettingsPanel::Hit::Plus, 1).x + 5, find(menu::SettingsPanel::Hit::Plus, 1).y + 30);    // well inside the row
    p.pointerDown();                                        // steps on press ...
    CHECK(host.v["SnapTurnAngle"] == 50);
    p.tick(0.0);
    p.tick(0.2);
    CHECK(host.v["SnapTurnAngle"] == 50);                   // ... not yet repeating
    p.tick(0.6);
    p.tick(0.7);
    CHECK(host.v["SnapTurnAngle"] > 50);                    // ... then repeating while held
    p.pointerUp();

    host.v["TurnSpeed"] = 0.15;
    click(p, find(menu::SettingsPanel::Hit::Minus, 2));
    CHECK(std::abs(host.v["TurnSpeed"] - 0.14) < 1e-9);     // no floating point drift (0.15 - 0.01)

    host.v["SnapTurnAngle"] = 90;
    click(p, find(menu::SettingsPanel::Hit::Plus, 1));
    CHECK(host.v["SnapTurnAngle"] == 90);                   // clamps at max

    // pressing on one control and releasing on another must not trigger the second
    host.v["SnapTurning"] = 0;
    auto t = find(menu::SettingsPanel::Hit::Toggle, 0);
    p.pointerMove(t.x + 5, t.y + 5);
    p.pointerDown();
    p.pointerMove(5, 5);
    p.pointerUp();
    CHECK(host.v["SnapTurning"] == 0.0);

    // tabs, choice, button, reset
    changedLayers();
    click(p, p.hits()[1]);                                  // CONTROLS tab
    CHECK(p.page() == 1);
    {
        auto ch = changedLayers();
        CHECK(has(ch, Panel::kLayerTabs) && has(ch, Panel::kLayerRow0) && !has(ch, Panel::kLayerBase));   // base is never re-sent
        CHECK(p.layer(Panel::kLayerHotTab0 + 1).canvas.width() > 1);
        CHECK(p.layer(Panel::kLayerRow0 + 6).visible && !p.layer(Panel::kLayerRow0 + 7).visible);
    }
    host.v["AimMode"] = 2;
    click(p, find(menu::SettingsPanel::Hit::Plus, 1));              // arrows walk through the options and wrap
    CHECK(host.v["AimMode"] == 0);
    click(p, find(menu::SettingsPanel::Hit::Minus, 1));
    CHECK(host.v["AimMode"] == 2);
    click(p, find(menu::SettingsPanel::Hit::Minus, 1));
    CHECK(host.v["AimMode"] == 1);
    click(p, find(menu::SettingsPanel::Hit::Plus, 1));
    host.v["AimMode"] = 2;
    host.v["LeftHanded"] = 1;
    for (auto& h : p.hits()) if (h.type == menu::SettingsPanel::Hit::ResetPage) { click(p, h); break; }
    CHECK(host.v["LeftHanded"] == 0 && host.v["AimMode"] == 2);
    for (auto& h : p.hits()) if (h.type == menu::SettingsPanel::Hit::Close) { click(p, h); break; }
    CHECK(host.lastAction == "close");

    p.scroll(-1);
    CHECK(p.page() == 2);
    p.scroll(10);
    CHECK(p.page() == 1);


    // Redrawing something that did not change must not cost an upload (USE DEFAULTS on defaults, reopening the panel).
    {
        p.setPage(0);
        host.v["SnapTurning"] = 1; host.v["SnapTurnAngle"] = 45; host.v["TurnSpeed"] = 0.15; host.v["6DOF"] = 1; host.v["VignetteWalking"] = 0; host.v["VignetteAfterPortal"] = 1; host.v["MenuDistance"] = 1.3;
        p.invalidate(); changedLayers();
        for (auto& h : p.hits()) if (h.type == menu::SettingsPanel::Hit::ResetPage) { click(p, h); break; }
        CHECK(changedLayers().empty());
        p.invalidate();
        CHECK(changedLayers().empty());
        host.v["SnapTurnAngle"] = 60;                       // a real change behind our back is picked up
        p.invalidate();
        auto ch = changedLayers();
        CHECK(has(ch, Panel::kLayerRow0 + 1) && has(ch, Panel::kLayerHotRow0 + 1) && !has(ch, Panel::kLayerBase));
        host.v["SnapTurnAngle"] = 45;
        p.invalidate(); changedLayers();
    }

    // Holding an arrow redraws only the pointed-at row layer, and releasing it puts the look back.
    {
        auto plus = find(menu::SettingsPanel::Hit::Plus, 1);
        p.pointerMove(plus.x + 5, plus.y + 5);
        changedLayers();
        p.pointerDown();
        p.pointerUp();
        changedLayers();
        host.v["SnapTurnAngle"] = 45;
        p.invalidate(); changedLayers();
        p.pointerDown();                                    // held
        auto ch = changedLayers();
        CHECK(has(ch, Panel::kLayerHotRow0 + 1) && !has(ch, Panel::kLayerBase) && !has(ch, Panel::kLayerTabs));
        p.pointerUp();
        ch = changedLayers();
        CHECK(has(ch, Panel::kLayerHotRow0 + 1));
        p.pointerLeave(); changedLayers();
    }


    // Holding an arrow for a few seconds must not send a picture for every step.
    {
        p.setPage(2);
        host.v["ViewmodelPosCustomOffsetX"] = 0;
        p.invalidate(); changedLayers();
        auto plus = find(menu::SettingsPanel::Hit::Plus, 0);
        p.pointerMove(plus.x + 5, plus.y + 5);
        changedLayers();
        p.tick(10.0);
        p.pointerDown();
        changedLayers();
        int uploads = 0;
        for (double t = 10.0; t < 13.0; t += 0.016)         // three seconds at 60 frames per second
        {
            p.tick(t);
            for (int l : changedLayers()) { (void)l; ++uploads; }
            CHECK(!p.layer(Panel::kLayerRow0).pixels);       // the covered idle row is never sent while held
        }
        CHECK(host.v["ViewmodelPosCustomOffsetX"] > 3);      // it did keep stepping
        CHECK(uploads <= 3.0 / 0.25 + 5);
        p.pointerUp();
        p.pointerLeave();
        auto ch = changedLayers();
        CHECK(has(ch, Panel::kLayerRow0 + 0));               // final value reaches the idle row
        p.setPage(0);
        changedLayers();
    }

    pauseMenuTests();

    mainMenuTests();
    {
        Host h2;
        Panel q(&h2);
        q.openPauseMenu();
        q.update();
        CHECK(!q.hasPrevious() && !q.layer(Panel::kLayerPrevious).visible);
        const float y = q.layer(Panel::kLayerRow0 + 4).y + 20;         // VR settings
        q.pointerMove(400, y); q.pointerDown(); q.pointerUp();
        q.update();
        CHECK(q.screen() == Panel::Screen::Settings && q.hasPrevious() && q.navigationDirection() == 1);
        CHECK(q.layer(Panel::kLayerPrevious).visible && q.layer(Panel::kLayerPrevious).pixels);
        const int seen = q.navigation();
        q.setPage(2);                                                  // a tab is not another screen
        CHECK(q.navigation() == seen);
        CHECK(q.back() && q.navigationDirection() == -1 && !q.hasPrevious());
        CHECK(!q.back());                                              // first screen: the caller closes the menu
        // trembling on the line between two rows keeps the one that is lit
        q.update();
        const float top = q.layer(Panel::kLayerRow0 + 1).y;
        q.pointerMove(400, top + 30);
        for (float wobble : { 62.f, 66.f, 58.f, 70.f, -6.f, 72.f })
        {
            q.pointerMove(400, top + wobble);
            q.update();
            CHECK(q.layer(Panel::kLayerHotRow0 + 1).visible);
        }
        q.pointerMove(400, top + 90);                                  // clearly on the next one
        q.update();
        CHECK(q.layer(Panel::kLayerHotRow0 + 2).visible && !q.layer(Panel::kLayerHotRow0 + 1).visible);
    }
    saveListTests();

    // The panel is never bigger than the layers it has room for.
    CHECK(Panel::kLayerCount == 35);

    std::printf(failures ? "%d FAILED\n" : "all menu tests passed\n", failures);
    return failures ? 1 : 0;
}
