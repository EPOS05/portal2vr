// Draws the settings panel and pause menu to PPM files so the look can be checked on any machine:
//   g++ -std=c++17 preview.cpp settings_panel.cpp save_list.cpp canvas.cpp -o preview && ./preview outdir
#include "settings_panel.h"
#include <cstdio>
#include <map>
#include <string>

struct FakeHost : menu::SettingsHost
{
    std::map<std::string, double> v{ { "TurnSpeed", 0.15 }, { "SnapTurnAngle", 45 }, { "VRScale", 43.2 }, { "IPDScale", 1.0 },
                                     { "AimMode", 2 }, { "6DOF", 1 }, { "SnapTurning", 1 }, { "ViewmodelPosCustomOffsetX", 1.3 },
                                     { "MenuDistance", 1.3 }, { "PauseMenuVR", 1 }, { "GunCollision", 1 },
                                     { "Captions", 0 }, { "GameFunneling", 1 }, { "GameHints", 1 }, { "GameVolume", 70 }, { "GameMusic", 50 } };
    double get(const std::string& k) override { return v[k]; }
    void set(const std::string& k, double x) override { v[k] = x; }
    void action(const std::string& a) override { std::printf("action %s\n", a.c_str()); }
    int unlockedChapters() override { return 9; }
    std::vector<menu::SaveEntry> saves() override
    {
        std::vector<menu::SaveEntry> s;
        for (int i = 0; i < 9; ++i)
            s.push_back({ std::to_string(i), menu::saveTitle(i < 3 ? "sp_a2_intro" : "sp_a1_intro3"), i == 1 ? "auto  21-12-2026  20:14" : "22-12-2026  19:02" });
        return s;
    }
};

static void save(const menu::Canvas& c, const std::string& path, bool overScene = true)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", c.width(), c.height());
    const uint8_t* d = c.data();
    for (int i = 0; i < c.width() * c.height(); ++i)
    {
        // composite over a mid-grey "game scene" so the translucency is visible in the preview
        float a = overScene ? d[i * 4 + 3] / 255.f : 1.f;
        for (int k = 0; k < 3; ++k) { unsigned char o = (unsigned char)(d[i * 4 + k] * a + 90 * (1 - a)); std::fwrite(&o, 1, 1, f); }
    }
    std::fclose(f);
}

static void settle(menu::SettingsPanel& p)
{
    p.update();
    for (int i = 0; i < menu::SettingsPanel::kLayerCount; ++i) p.layer(i).pixels = false;
}

int main(int argc, char** argv)
{
    std::string dir = argc > 1 ? argv[1] : ".";
    FakeHost host;
    menu::SettingsPanel p(&host);
    menu::Canvas out(menu::SettingsPanel::kWidth, menu::SettingsPanel::kHeight);
    for (int page = 0; page < 5; ++page)
    {
        p.setPage(page);
        if (page == 0) p.pointerMove(700, 340);   // hover over the "snap turn angle" row
        if (page == 1) p.pointerMove(900, 330);
        settle(p);
        p.compose(out);
        save(out, dir + "/page" + std::to_string(page) + ".ppm");
    }
    // the pause menu: first screen, load game, exit
    auto pause = [&](const char* name, int row) {
        const float y = 176 + row * 64 + 30;
        p.pointerMove(400, y);
        settle(p);
        p.compose(out);
        save(out, dir + "/" + name + ".ppm");
    };
    auto clickRow = [&](int row) {
        p.pointerMove(400, 176 + row * 64 + 30);
        p.pointerDown();
        p.pointerUp();
    };
    p.openPauseMenu();
    pause("home", 0);
    clickRow(2);
    pause("load", 1);
    p.back();
    clickRow(6);
    pause("exit", 1);

    p.openMainMenu();
    pause("main", 0);
    clickRow(1);
    pause("newgame", 2);

    // the three panels side by side: a dialog with the list it came from, and the main menu
    using P = menu::SettingsPanel;
    auto panels = [&](const char* name) {
        menu::Canvas mid(P::kWidth, P::kHeight), all(P::kPrevWidth + P::kWidth + P::kSideWidth + 80, P::kHeight);
        all.clear(menu::rgb(0, 0, 0, 0));
        p.compose(mid);
        if (p.hasPrevious()) all.blit(p.layer(P::kLayerPrevious).canvas, 0, (P::kHeight - P::kPrevHeight) / 2);
        all.blit(mid, P::kPrevWidth + 40, 0);
        for (int i = 0; i <= P::kMaxRows; ++i)
            if (p.layer(P::kLayerHint0 + i).visible)
                all.blit(p.layer(P::kLayerHint0 + i).canvas, P::kPrevWidth + P::kWidth + 80, (P::kHeight - P::kSideHeight) / 2);
        save(all, dir + "/" + name + ".ppm");
    };
    p.openPauseMenu();
    settle(p);
    clickRow(4);
    p.pointerMove(400, 176 + 64 + 30);
    settle(p);
    panels("panels");
    p.openMainMenu();
    p.pointerMove(400, 176 + 30);
    settle(p);
    panels("panels-main");

    {
        const char* names[] = { "A", "B", "X", "Right Trigger", "Left Trigger", "Right Grip", "Left Joystick" };
        menu::Canvas sheet(7 * (P::kHintIcon + 16), P::kHintIcon + 16), icon(P::kHintIcon, P::kHintIcon);
        sheet.clear(menu::rgb(160, 165, 170));
        for (int i = 0; i < 7; ++i)
        {
            P::drawHintIcon(icon, names[i]);
            sheet.blit(icon, 8 + i * (P::kHintIcon + 16), 8);
        }
        save(sheet, dir + "/icons.ppm");
    }

    return 0;
}
