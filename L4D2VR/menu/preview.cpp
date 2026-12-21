// Draws the settings panel to PPM files so the look can be checked on any machine:
//   g++ -std=c++17 preview.cpp settings_panel.cpp canvas.cpp -o preview && ./preview outdir
#include "settings_panel.h"
#include <cstdio>
#include <map>
#include <string>

struct FakeHost : menu::SettingsHost
{
    std::map<std::string, double> v{ { "TurnSpeed", 0.15 }, { "SnapTurnAngle", 45 }, { "VRScale", 43.2 }, { "IPDScale", 1.0 },
                                     { "AimMode", 2 }, { "6DOF", 1 }, { "SnapTurning", 1 }, { "ViewmodelPosCustomOffsetX", 1.3 } };
    double get(const std::string& k) override { return v[k]; }
    void set(const std::string& k, double x) override { v[k] = x; }
    void action(const std::string& a) override { std::printf("action %s\n", a.c_str()); }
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
    for (int page = 0; page < 4; ++page)
    {
        p.setPage(page);
        if (page == 0) p.pointerMove(700, 340);   // hover over the "snap turn angle" row
        if (page == 1) p.pointerMove(900, 330);
        settle(p);
        p.compose(out);
        save(out, dir + "/page" + std::to_string(page) + ".ppm");
    }
    menu::Canvas tab(menu::SettingsPanel::kTabWidth, menu::SettingsPanel::kTabHeight);
    menu::SettingsPanel::drawTab(tab, false);
    save(tab, dir + "/tab.ppm");
    return 0;
}
