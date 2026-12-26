// Glue between the in-game VR settings panel (menu/settings_panel.*) and the rest of the mod:
// the SteamVR overlay it is shown on, the laser pointer, and the values in VR/config.txt.
#include "menu/backdrop.h"
#include "vr.h"
#include <Windows.h>
#include "menu/menu_movie.h"
#include "menu/video_texture.h"
#include "menu/assemble.h"
#include "sdk.h"
#include "game.h"
#include "menu/settings_panel.h"
#include "menu/config_patch.h"
#include "menu/pointer.h"
#include "mod_log.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <system_error>
#include <vector>
#include <sstream>
#include <unordered_map>

// Performance statistics of the menu panels, for chasing stutter. Off; remove the // below and rebuild to get them in
// p2vr_mod.log as "stat:" lines.
//#define P2VR_PANEL_STATS

namespace
{
const char *kConfigPath = "VR\\config.txt";

// The open panel: centered in front of you, within easy reach of the eyes (how far is the MenuDistance setting),
// a bit below eye level and tipped back to face you.
const float kPanelWidthMeters = 1.1f;
const float kPanelSideAngleDeg = 0.f;
const float kPanelDrop = 0.14f;         // below eye level
const float kPanelHeightMeters = kPanelWidthMeters * menu::SettingsPanel::kHeight / menu::SettingsPanel::kWidth;
const float kMetersPerPixel = kPanelWidthMeters / menu::SettingsPanel::kWidth;
const float kPrevWidthMeters = menu::SettingsPanel::kPrevShownWidth * kMetersPerPixel;
const float kSideWidthMeters = menu::SettingsPanel::kSideWidth * kMetersPerPixel;
const float kWingGapMeters = 0.03f;
const float kWingAngleDeg = 30.f;
const double kSlideSeconds = 0.25;
const double kAssembleSeconds = 0.75;        // a dialog opened from the main menu, or closed back to it
const float kSlidePixels = 320.f;
// The little "VR SETTINGS" tab that opens it, bottom right of the menu.
const float kTabWidthMeters = 0.62f;
const float kTabDistance = 2.5f;
const float kTabSideAngleDeg = 21.f;
const float kTabDrop = 0.62f;

long long nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

double nowSeconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// --- how the pictures reach SteamVR ------------------------------------------------------------------------------------
// Every picture goes in with SetOverlayRaw. SteamVR answers each one with a VREvent_ImageLoaded (or ImageFailed) event
// for that overlay, and if those events are never read it starts refusing every picture (RequestFailed, error 23)
// after about 200 of them per game run. So the events are read and thrown away (drainImageEvents below).
vr::EVROverlayError sendPicture(vr::IVROverlay *overlay, vr::VROverlayHandle_t h, const menu::Canvas &c)
{
    return overlay->SetOverlayRaw(h, (void *)c.data(), c.width(), c.height(), 4);
}

#ifdef P2VR_PANEL_STATS
int g_uploads = 0, g_uploadsTotal = 0;      // pictures sent since the panel was last opened, and in this game run
int g_imageEvents = 0;                      // ImageLoaded events read
double g_maxUploadMs = 0;                   // slowest SetOverlayRaw call
double g_maxUpdateMs = 0;                   // slowest redraw of the panel's own pictures
std::string msText(double ms)
{
    char t[16];
    snprintf(t, sizeof(t), "%.1f", ms);
    return t;
}
#endif

// Reads and drops the events of an overlay, ImageLoaded / ImageFailed above all.
void drainImageEvents(vr::IVROverlay *overlay, vr::VROverlayHandle_t h)
{
    if (h == vr::k_ulOverlayHandleInvalid) return;
    vr::VREvent_t ev;
    static int failed = 0;
    while (overlay->PollNextOverlayEvent(h, &ev, sizeof(ev)))
    {
#ifdef P2VR_PANEL_STATS
        if (ev.eventType == vr::VREvent_ImageLoaded) ++g_imageEvents;
#endif
        if (ev.eventType == vr::VREvent_ImageFailed && ++failed <= 10)
            modLog("menu", "error: SteamVR could not load a picture (ImageFailed event)");
    }
}
// Overlays that got a picture lately, and until when their events are read (the events arrive a little later)
double g_drainUntil[64][2] = {};

// Maps config keys to the live values in VR. Written once, used for both reading and applying.
struct Binding
{
    std::function<double()> get;
    std::function<void(double)> set;       // empty = only saved to the file (needs a restart)
    bool isInteger = false;                // written as 2 instead of 2.0
    bool isBool = false;
};
} // namespace

class VRSettingsHost : public menu::SettingsHost
{
public:
    explicit VRSettingsHost(VR *vr) : m_VR(vr)
    {
        auto f = [&](const char *key, float &ref) { m_Bindings[key] = { [&ref] { return (double)ref; }, [&ref](double v) { ref = (float)v; }, false, false }; };
        auto b = [&](const char *key, bool &ref) { m_Bindings[key] = { [&ref] { return ref ? 1.0 : 0.0; }, [&ref](double v) { ref = v > 0.5; }, false, true }; };

        b("SnapTurning", vr->m_SnapTurning);
        f("SnapTurnAngle", vr->m_SnapTurnAngle);
        f("TurnSpeed", vr->m_TurnSpeed);
        b("LeftHanded", vr->m_LeftHanded);
        f("VRScale", vr->m_VRScale);
        f("IPDScale", vr->m_IpdScale);
        b("6DOF", vr->m_6DOF);
        b("RoomScale", vr->m_RoomScale);
        b("RoomScalePortals", vr->m_RoomScalePortals);
        b("GunCollision", vr->m_GunCollision);
        b("PauseMenuVR", vr->m_PauseMenuVR);
        f("MenuDistance", vr->m_MenuDistance);
        f("CrosshairSize", vr->m_CrosshairSize);
        f("HapticStrength", vr->m_HapticStrength);
        f("HeldObjectGap", vr->m_HeldObjectGap);
        b("PhysicalCrouch", vr->m_PhysicalCrouch);
        b("FastSubmit", vr->m_FastSubmit);
        b("ApplyPitchAndRollPortalRotationOffset", vr->m_ApplyPitchAndRollPortalRotationOffset);
        f("VignetteWalking", vr->m_VignetteWalking);
        f("VignetteAfterPortal", vr->m_VignetteAfterPortal);
        m_Bindings["AimMode"] = { [vr] { return (double)vr->m_AimMode; }, [vr](double v) { vr->m_AimMode = (int)v; }, true, false };
        // Only read when the game starts, so the new value is saved but not applied live.
        m_Bindings["AntiAliasing"] = { [vr] { return (double)vr->m_AntiAliasing; }, {}, true, false };
        m_Bindings["RenderWindow"] = { [vr] { return (double)vr->m_RenderWindow; }, [vr](double v) { vr->m_RenderWindow = v > 0.5 ? 1 : 0; }, true, false };
        f("ViewmodelPosCustomOffsetX", vr->m_ViewmodelPosCustomOffset.x);
        f("ViewmodelPosCustomOffsetY", vr->m_ViewmodelPosCustomOffset.y);
        f("ViewmodelPosCustomOffsetZ", vr->m_ViewmodelPosCustomOffset.z);
        f("ViewmodelAngCustomOffsetX", vr->m_ViewmodelAngCustomOffset.x);
        f("ViewmodelAngCustomOffsetY", vr->m_ViewmodelAngCustomOffset.y);
        f("ViewmodelAngCustomOffsetZ", vr->m_ViewmodelAngCustomOffset.z);
    }

    // The AntiAliasing value shown in the panel is the one that will be used next start, which may differ from
    // the one in use now, so remember what the user picked.
    double get(const std::string &key) override
    {
        auto pending = m_Shown.find(key);
        if (pending != m_Shown.end()) return pending->second;
        if (isGameSetting(key)) return gameValue(key);
        auto it = m_Bindings.find(key);
        return it == m_Bindings.end() ? 0.0 : it->second.get();
    }

    void set(const std::string &key, double value) override
    {
        if (isGameSetting(key))
        {
            if (std::fabs(gameValue(key) - value) >= 0.5) setGameValue(key, (int)std::llround(value));
            return;
        }
        auto it = m_Bindings.find(key);
        if (it == m_Bindings.end()) return;
        const Binding &bd = it->second;

        // Nothing to do (and nothing to write to disk) when the value is already what was asked for.
        // USE DEFAULTS on a page that is already at its defaults must not rewrite config.txt.
        if (std::fabs(get(key) - value) < 1e-6) return;

        if (bd.set) bd.set(value);
        else m_Shown[key] = value;

        std::string text = bd.isBool ? (value > 0.5 ? "true" : "false")
                         : bd.isInteger ? std::to_string((long long)std::llround(value))
                                        : menu::formatConfigNumber(value);
        for (auto &p : m_Pending)
            if (p.first == key) { p.second = text; m_LastChange = nowSeconds(); return; }
        m_Pending.emplace_back(key, text);
        m_LastChange = nowSeconds();
        if (m_Pending.size() == 1) m_PendingSince = m_LastChange;
    }

    void action(const std::string &name) override
    {
        if (name == "recenter")
        {
            m_VR->ResetPosition();
            m_VR->RepositionSettingsPanel();        // the menu and what is behind it come along
        }
        else if (name == "close") m_VR->m_SettingsOpen = false;
        // the VR menus
        else if (name == "resume") m_VR->m_Game->ClientCmd_Unrestricted("gameui_hide");
        else if (name == "classic") m_VR->m_MenuClassic = true;
        else if (name == "quit") m_VR->m_Game->ClientCmd_Unrestricted("quit");
        else if (name == "exit")
        {
            // In the order Portal 2's own button does it. A bare "disconnect" left its pause screen on top.
            m_VR->m_Game->ClientCmd_Unrestricted("gameui_hide");
            m_VR->m_Game->ClientCmd_Unrestricted("disconnect");
            m_VR->m_ExitSteps = 10;         // then bring the menu back up (see UpdateSettingsPanel)
        }
        else if (name.rfind("map:", 0) == 0 && menu::safeSaveName(name.substr(4)))
        {
            const std::string command = "map " + name.substr(4);
            m_VR->m_Game->ClientCmd_Unrestricted(command.c_str());
        }
        else if (name == "save")
        {
            // Portal 2 names a manual save after the second it was made
            const std::string command = "save " + std::to_string((long long)std::time(nullptr));
            m_VR->m_Game->ClientCmd_Unrestricted(command.c_str());
        }
        else if (name.rfind("load:", 0) == 0 && menu::safeSaveName(name.substr(5)))
        {
            const std::string command = "load " + name.substr(5);
            m_VR->m_Game->ClientCmd_Unrestricted(command.c_str());
        }
    }

    // The game runs in its own folder, the same way VR/config.txt is found
    std::vector<menu::SaveEntry> saves() override { return menu::listSaves("portal2/SAVE"); }
    int unlockedChapters() override { return menu::unlockedChapters("portal2/cfg/config.cfg", "portal2/SAVE"); }

    // Writes the changes made since the last call into VR/config.txt (comments and unknown options are kept).
    // Done a few times a second instead of on every click so holding "+" doesn't hit the disk 15 times a second.
    void flush(bool force)
    {
        if (m_Pending.empty()) return;
        // while an arrow is held the value changes ~16 times a second: write once it settles (or every 2 s at most)
        if (!force && nowSeconds() - m_LastChange < 0.3 && nowSeconds() - m_PendingSince < 2.0) return;

        m_VR->m_LastOwnWriteMs = nowMs();
        std::string text;
        {
            std::ifstream in(kConfigPath, std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            text = ss.str();
        }

        std::string patched = menu::patchConfig(text, m_Pending);
        {
            std::ofstream out(kConfigPath, std::ios::binary | std::ios::trunc);
            if (!out) return;       // keep the changes queued, try again next time
            out << patched;
        }
        m_Pending.clear();
        m_VR->m_LastOwnWriteMs = nowMs();

        try
        {
            m_VR->m_OwnConfigWriteStamp = std::filesystem::last_write_time(kConfigPath).time_since_epoch().count();
        }
        catch (...) {}
    }

private:
    // The GAME page holds nothing of its own: it shows Portal 2's settings as they are and changes them in the game,
    // which saves them itself.
    static bool isGameSetting(const std::string &key)
    {
        return key == "Captions" || key == "GameFunneling" || key == "GameHints" || key == "GameVolume" || key == "GameMusic";
    }

    double gameValue(const std::string &key)
    {
        // a command takes a frame to run: until then, show what was asked for
        const auto asked = m_Asked.find(key);
        if (asked != m_Asked.end() && nowSeconds() - asked->second.second < 0.5) return asked->second.first;

        Game *game = m_VR->m_Game;
        if (key == "Captions")
            return game->ConVarValue("closecaption", 0) == 0 ? 0 : game->ConVarValue("cc_subtitles", 0) != 0 ? 1 : 2;
        if (key == "GameFunneling") return game->ConVarValue("sv_player_funnel_into_portals", 1) != 0 ? 1 : 0;
        if (key == "GameHints") return game->ConVarValue("gameinstructor_enable", 1) != 0 ? 1 : 0;
        const float volume = game->ConVarValue(key == "GameVolume" ? "volume" : "snd_musicvolume", 1);
        return std::round(volume * 100.f);
    }

    void setGameValue(const std::string &key, int value)
    {
        std::string command;
        if (key == "Captions")
            command = value == 0 ? "closecaption 0" : std::string("closecaption 1; cc_subtitles ") + (value == 1 ? "1" : "0");
        else if (key == "GameFunneling") command = "sv_player_funnel_into_portals " + std::to_string(value);
        else if (key == "GameHints") command = "gameinstructor_enable " + std::to_string(value);
        else command = std::string(key == "GameVolume" ? "volume " : "snd_musicvolume ") + std::to_string(value / 100.f);
        m_VR->m_Game->ClientCmd_Unrestricted(command.c_str());
        m_Asked[key] = { (double)value, nowSeconds() };
    }

    VR *m_VR;
    std::unordered_map<std::string, std::pair<double, double>> m_Asked;     // value, when
    std::unordered_map<std::string, Binding> m_Bindings;
    std::unordered_map<std::string, double> m_Shown;
    std::vector<std::pair<std::string, std::string>> m_Pending;
    double m_PendingSince = 0, m_LastChange = 0;
};

namespace
{
vr::HmdMatrix34_t placeInFront(const vr::HmdMatrix34_t &hmd, float sideDeg, float distance, float drop, bool tipBack = false)
{
    const float hx = hmd.m[0][3], hy = hmd.m[1][3], hz = hmd.m[2][3];

    // flat forward direction of the head (OpenVR: -z is forward)
    float fx = -hmd.m[0][2], fz = -hmd.m[2][2];
    float len = sqrtf(fx * fx + fz * fz);
    if (len < 0.001f) { fx = 0.f; fz = -1.f; len = 1.f; }
    fx /= len; fz /= len;

    // turn that direction to the right by sideDeg
    const float a = sideDeg * 3.14159265f / 180.f;
    const float dx = fx * cosf(a) - fz * sinf(a);
    const float dz = fx * sinf(a) + fz * cosf(a);

    const float px = hx + dx * distance, pz = hz + dz * distance, py = hy - drop;

    // face the head
    float nx = hx - px, nz = hz - pz;
    const float nl = sqrtf(nx * nx + nz * nz);
    nx /= nl; nz /= nl;

    // tip it so it faces eyes that are above it
    const float tip = tipBack ? atanf(drop / distance) : 0.f;
    const float s = sinf(tip), co = cosf(tip);
    return vr::HmdMatrix34_t{ nz, -nx * s, nx * co, px,
                              0.f, co, s, py,
                              -nx, -nz * s, nz * co, pz };
}
} // namespace

// Puts one layer of the panel where it belongs on the panel plane. The layers are cut out of the panel, so the
// position is the panel's centre moved by the layer's offset, and the width is the layer's share of the panel's width.
// `tier` lifts layers that are drawn on top of others a hair towards the viewer as well as raising their sort order.
static menu::Plane middlePlane(const vr::HmdMatrix34_t &m)
{
    menu::Plane p;
    for (int i = 0; i < 3; ++i) { p.r[i] = m.m[i][0]; p.u[i] = m.m[i][1]; p.n[i] = m.m[i][2]; p.c[i] = m.m[i][3]; }
    return p;
}

// `slide` runs from 0 to 1 after going to another screen (direction +1 deeper, -1 back).
static void placeLayer(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, vr::ETrackingUniverseOrigin space,
                       const vr::HmdMatrix34_t &panel, const menu::SettingsPanel::Layer &l, int tier,
                       float slide, int direction)
{
    using P = menu::SettingsPanel;
    const menu::Plane middle = middlePlane(panel);
    menu::Plane p = middle;
    float width = l.w * kMetersPerPixel, dx = 0, dy = 0;
    const float eased = 1.f - (1.f - slide) * (1.f - slide) * (1.f - slide);

    if (l.plane == 0)
    {
        dx = (l.x + l.w / 2 - P::kWidth / 2.f + direction * (1.f - eased) * kSlidePixels) * kMetersPerPixel;
        dy = (P::kHeight / 2.f - (l.y + l.h / 2)) * kMetersPerPixel;
    }
    else
    {
        width = l.plane < 0 ? kPrevWidthMeters : kSideWidthMeters;
        p = menu::wingPlane(middle, l.plane, kPanelWidthMeters, width, kWingGapMeters, kWingAngleDeg);
        if (l.plane < 0 && direction > 0)     // the screen you leave shrinks and moves from the middle to the left
        {
            auto mix = [&](float a, float b) { return a + (b - a) * eased; };
            width = mix(kPanelWidthMeters, width);
            for (int i = 0; i < 3; ++i)
            {
                p.c[i] = mix(middle.c[i], p.c[i]);
                p.r[i] = mix(middle.r[i], p.r[i]);
                p.n[i] = mix(middle.n[i], p.n[i]);
            }
        }
    }

    const float dz = tier * 0.002f;
    vr::HmdMatrix34_t m;
    for (int i = 0; i < 3; ++i)
    {
        m.m[i][0] = p.r[i];
        m.m[i][1] = p.u[i];
        m.m[i][2] = p.n[i];
        m.m[i][3] = p.c[i] + p.r[i] * dx + p.u[i] * dy + p.n[i] * dz;
    }
    overlay->SetOverlayWidthInMeters(handle, width);
    overlay->SetOverlayTransformAbsolute(handle, space, &m);
}

constexpr float kWaitingLight = 0.6f;           // the screen waiting on the left is dimmed

static int layerTier(int layer)
{
    using P = menu::SettingsPanel;
    if (layer == P::kLayerBase) return 0;
    if (layer >= P::kLayerHotRow0 && layer < P::kLayerHint0) return 2;      // the pointed-at looks lie on top
    return 1;
}

void VR::InitSettingsPanel()
{
    static_assert(kSettingsLayerCount == menu::SettingsPanel::kLayerCount, "update kSettingsLayerCount in vr.h");

    m_SettingsHost = new VRSettingsHost(this);
    m_SettingsPanel = new menu::SettingsPanel(m_SettingsHost);
    // The panel's overlays are made ONCE, here, and only ever hidden / shown / re-sent after that. Making new ones
    // every time the panel opened ran into SteamVR's limit on overlays after a handful of opens (destroyed overlays
    // are evidently not given back): every upload was then refused (RequestFailed) and the panel froze.
    for (int l = 0; l < kSettingsLayerCount; ++l)
    {
        m_SettingsHandles[l][0] = m_SettingsHandles[l][1] = vr::k_ulOverlayHandleInvalid;
        CreateSettingsLayer(l);
    }
    InitMenuLaser();
    const char *tabKeys[2] = { "P2VRSettingsTabIdle", "P2VRSettingsTabHot" };
    const vr::HmdVector2_t tabScale = { (float)menu::SettingsPanel::kTabWidth, (float)menu::SettingsPanel::kTabHeight };
    for (int i = 0; i < 2; ++i)
    {
        m_Overlay->CreateOverlay(tabKeys[i], "Portal 2 VR Complete Settings tab", &m_TabHandles[i]);
        m_Overlay->SetOverlayInputMethod(m_TabHandles[i], vr::VROverlayInputMethod_Mouse);
        m_Overlay->SetOverlayWidthInMeters(m_TabHandles[i], kTabWidthMeters);
        m_Overlay->SetOverlayMouseScale(m_TabHandles[i], &tabScale);
        m_Overlay->SetOverlaySortOrder(m_TabHandles[i], 20);

        // The tab never changes, so both looks are uploaded once here
        menu::Canvas c(menu::SettingsPanel::kTabWidth, menu::SettingsPanel::kTabHeight);
        menu::SettingsPanel::drawTab(c, i == 1);
        sendPicture(m_Overlay, m_TabHandles[i], c);
        g_drainUntil[menu::SettingsPanel::kLayerCount + i][0] = nowSeconds() + 1.5;
    }
}

// The tab says where it leads. Its two pictures are only sent again when that changes.
void VR::DrawSettingsTab()
{
    if (m_TabDrawnToMenu == (int)m_TabToMenu) return;
    m_TabDrawnToMenu = (int)m_TabToMenu;
    for (int i = 0; i < 2; ++i)
    {
        menu::Canvas c(menu::SettingsPanel::kTabWidth, menu::SettingsPanel::kTabHeight);
        menu::SettingsPanel::drawTab(c, i == 1, m_TabToMenu ? "VR MENU" : "VR SETTINGS");
        sendPicture(m_Overlay, m_TabHandles[i], c);
        g_drainUntil[menu::SettingsPanel::kLayerCount + i][0] = nowSeconds() + 1.5;
    }
}

// Creates the SteamVR overlay(s) of one panel layer, hidden and without a picture. Called once per layer, at start.
void VR::CreateSettingsLayer(int l)
{
    // layers that get re-sent while they are on screen (rows, tabs, background) have two overlays that are swapped
    const int copies = m_SettingsPanel->layer(l).buffered ? 2 : 1;
    for (int b = 0; b < 2; ++b)
    {
        m_SettingsHandles[l][b] = vr::k_ulOverlayHandleInvalid;
        if (b >= copies) continue;
        const std::string key = "P2VRSettings" + std::to_string(l) + (b ? "B" : "A");
        const vr::EVROverlayError cerr = m_Overlay->CreateOverlay(key.c_str(), "Portal 2 VR Complete Settings", &m_SettingsHandles[l][b]);
        if (cerr != vr::VROverlayError_None)
            modLog("menu", "error: CreateOverlay " + key + " failed (error " + std::to_string((int)cerr) + ")");
        m_Overlay->SetOverlayWidthInMeters(m_SettingsHandles[l][b], kPanelWidthMeters);
        m_Overlay->SetOverlaySortOrder(m_SettingsHandles[l][b], 20 + layerTier(l));        // above the menu overlay

        if (l == menu::SettingsPanel::kLayerPrevious)        // dimmed here, not in its picture: it can light up again
            m_Overlay->SetOverlayColor(m_SettingsHandles[l][b], kWaitingLight, kWaitingLight, kWaitingLight);

        // No SteamVR laser on the panel: see ProcessSettingsInput
        m_Overlay->SetOverlayInputMethod(m_SettingsHandles[l][b], vr::VROverlayInputMethod_None);
    }
    m_SettingsFront[l] = 0;
    m_SettingsShown[l] = false;
    m_SettingsUploaded[l] = false;
    m_SettingsFails[l] = 0;
    m_SettingsLastUpload[l] = 0;
}

// Hides one layer and forgets that it has a picture, so it is sent again the next time the panel opens.
void VR::HideSettingsLayer(int l, bool forgetPicture)
{
    for (int b = 0; b < 2; ++b)
        if (m_SettingsHandles[l][b] != vr::k_ulOverlayHandleInvalid)
            m_Overlay->HideOverlay(m_SettingsHandles[l][b]);
    m_SettingsShown[l] = false;
    m_SettingsFails[l] = 0;
    if (forgetPicture)
    {
        m_SettingsUploaded[l] = false;
        m_SettingsLastUpload[l] = 0;
    }
}

// Opening the panel: every picture is sent again into the (existing) overlays, a few per frame.
void VR::PrepareSettingsLayers()
{
#ifdef P2VR_PANEL_STATS
    modLog("menu", "stat: panel opened (uploads since last time: " + std::to_string(g_uploads) + ", total " + std::to_string(g_uploadsTotal) + ")");
    g_uploads = 0;
#endif
    // A hidden overlay keeps its picture, so reopening sends only what changed. Only the very first open sends everything.
    static bool firstOpen = true;
    for (int l = 0; l < kSettingsLayerCount; ++l)
        HideSettingsLayer(l, firstOpen);
    m_SettingsPanel->invalidate();
    m_SettingsPanel->update();
    if (firstOpen) m_SettingsPanel->resendAll();       // the overlays hold no pictures yet
    firstOpen = false;
}

// The change between the main menu and its dialogs (menu/assemble.h): one moving picture in place of the menu's
// layers, which take over once it is complete.
static vr::VROverlayHandle_t g_assemble = vr::k_ulOverlayHandleInvalid;
static menu::VideoTexture g_assembleTexture;
static bool g_assembling = false;
static bool g_disassembling = false;    // the same backwards: back to the main menu
static menu::SettingsPanel::Screen g_lastScreen = menu::SettingsPanel::Screen::Main;   // where the next change starts from
static bool g_newStale = true;          // the coming screen has to be composed again
static bool g_holding = false;          // other screens: the one being left stays up until the next can slide in
static bool g_holdShown = false;
// Going back is the forward slide in reverse: the screen waiting on the left comes to the middle and grows. Nothing is
// drawn or sent for it: the overlays that already hold those pictures are the ones that move.
static vr::VROverlayHandle_t g_return = vr::k_ulOverlayHandleInvalid;    // the one coming back; a spare between times
static bool g_returnShown = false;
static bool g_returning = false;
struct LeavingLayer { vr::VROverlayHandle_t handle; vr::HmdMatrix34_t at; };
static std::vector<LeavingLayer> g_leaving;     // the parts of the screen being closed, where they were
// going back, the help panel on the right leaves the same way, on its own clock (the tiles take longer)
static std::vector<LeavingLayer> g_helpLeaving;
static double g_helpLeftAt = 0;
static vr::ETrackingUniverseOrigin g_helpSpace;
static int g_flips = 0;                 // flip clicks played for this animation
constexpr int kFlips = 12;              // as Portal 2 does it: a run of the same click
constexpr double kFlipGap = 0.06;       // seconds between two
// the screen being left, and the one coming
static menu::Canvas g_oldScreen(menu::SettingsPanel::kWidth, menu::SettingsPanel::kHeight);
static menu::Canvas g_newScreen(menu::SettingsPanel::kWidth, menu::SettingsPanel::kHeight);

// Hides what is left of the leaving help panel. Its overlay shows the next help text later, so it gets its place and
// opacity back.
static void dropHelpLeaving(vr::IVROverlay *overlay)
{
    for (const LeavingLayer &leaving : g_helpLeaving)
    {
        overlay->HideOverlay(leaving.handle);
        overlay->SetOverlayTransformAbsolute(leaving.handle, g_helpSpace, &leaving.at);
        overlay->SetOverlayAlpha(leaving.handle, 1.f);
    }
    g_helpLeaving.clear();
}

static void hideAssembly(vr::IVROverlay *overlay)
{
    dropHelpLeaving(overlay);
    g_assembling = g_holding = g_returning = false;
    if (g_assemble != vr::k_ulOverlayHandleInvalid) overlay->HideOverlay(g_assemble);
    if (g_return != vr::k_ulOverlayHandleInvalid) overlay->HideOverlay(g_return);
    g_returnShown = false;
    g_leaving.clear();
}

// While a moving picture stands in for the panel, its layers wait (unseen) where they will be at rest.
static float restingSlide(float slide) { return g_assembling || g_returning ? 1.f : slide; }

// False if it cannot be shown; the screen then changes without it.
static bool showAssembly(vr::IVROverlay *overlay, IDirect3DDevice9 *device, vr::ETrackingUniverseOrigin space,
                         const vr::HmdMatrix34_t &panel, const menu::Canvas &from, const menu::Canvas &to, float t, bool closing)
{
    if (g_assemble == vr::k_ulOverlayHandleInvalid)
    {
        if (overlay->CreateOverlay("P2VRMenuAssemble", "Portal 2 VR Complete menu transition", &g_assemble) != vr::VROverlayError_None)
            return false;
        overlay->SetOverlaySortOrder(g_assemble, 30);
        overlay->SetOverlayInputMethod(g_assemble, vr::VROverlayInputMethod_None);
    }
    static menu::Picture frame;
    menu::transitionFrame(from, to, t, closing, frame);
    const vr::Texture_t *shared = g_assembleTexture.upload(device, frame);
    if (!shared || overlay->SetOverlayTexture(g_assemble, shared) != vr::VROverlayError_None)
        return false;
    menu::SettingsPanel::Layer whole;
    whole.plane = 0;
    whole.x = whole.y = -(float)menu::kTile;        // the tiles reach one past the panel
    whole.w = (float)frame.width;
    whole.h = (float)frame.height;
    placeLayer(overlay, g_assemble, space, panel, whole, 0, 1.f, 1);       // at the menu's depth: no jump in size
    overlay->SetOverlayAlpha(g_assemble, 1.f);
    overlay->ShowOverlay(g_assemble);
    return true;
}

// Part of a screen being left: it drifts to the right and fades. eased: 0 just started, 1 gone.
static void moveLeaving(vr::IVROverlay *overlay, vr::ETrackingUniverseOrigin space, const menu::Plane &middle,
                        const LeavingLayer &leaving, float eased)
{
    vr::HmdMatrix34_t out = leaving.at;
    for (int i = 0; i < 3; ++i)
        out.m[i][3] += middle.r[i] * eased * kSlidePixels * kMetersPerPixel - middle.n[i] * 0.01f;
    overlay->SetOverlayTransformAbsolute(leaving.handle, space, &out);
    overlay->SetOverlayAlpha(leaving.handle, 1.f - eased);
}

// Takes the help panel on its way out, with the same easing and time as going back a screen.
static void moveHelpLeaving(vr::IVROverlay *overlay, vr::ETrackingUniverseOrigin space, const vr::HmdMatrix34_t &panel,
                            double now)
{
    if (g_helpLeaving.empty()) return;
    const float s = (float)std::clamp((now - g_helpLeftAt) / kSlideSeconds, 0.0, 1.0);
    const float eased = 1.f - (1.f - s) * (1.f - s) * (1.f - s);
    for (const LeavingLayer &leaving : g_helpLeaving)
        moveLeaving(overlay, space, middlePlane(panel), leaving, eased);
    if (s >= 1.f) dropHelpLeaving(overlay);
}

// `s` from 0 to 1: the waiting screen goes from the left wing to the middle while the one being closed drifts off to
// the right and fades. Only positions change, so it is as smooth as the headset.
static void moveReturning(vr::IVROverlay *overlay, vr::ETrackingUniverseOrigin space, const vr::HmdMatrix34_t &panel, float s)
{
    const float eased = 1.f - (1.f - s) * (1.f - s) * (1.f - s);
    const menu::Plane middle = middlePlane(panel);
    if (g_returnShown)
    {
        const menu::Plane wing = menu::wingPlane(middle, -1, kPanelWidthMeters, kPrevWidthMeters, kWingGapMeters, kWingAngleDeg);
        vr::HmdMatrix34_t in;
        for (int i = 0; i < 3; ++i)
        {
            in.m[i][0] = wing.r[i] + (middle.r[i] - wing.r[i]) * eased;
            in.m[i][1] = middle.u[i];
            in.m[i][2] = wing.n[i] + (middle.n[i] - wing.n[i]) * eased;
            in.m[i][3] = wing.c[i] + (middle.c[i] - wing.c[i]) * eased;
        }
        overlay->SetOverlayWidthInMeters(g_return, kPrevWidthMeters + (kPanelWidthMeters - kPrevWidthMeters) * eased);
        overlay->SetOverlayTransformAbsolute(g_return, space, &in);
        const float light = kWaitingLight + (1.f - kWaitingLight) * eased;
        overlay->SetOverlayColor(g_return, light, light, light);
    }
    if (s >= 1.f) return;       // from here on those overlays get the new screen's pictures
    for (const LeavingLayer &leaving : g_leaving)
        moveLeaving(overlay, space, middle, leaving, eased);
}

// What is behind the main menu: the video Portal 2 itself shows there, so it matches the music. Without it (or with a
// VR\\menu_background.tga) a still picture.
static vr::VROverlayHandle_t g_backdrop = vr::k_ulOverlayHandleInvalid;
static bool g_backdropShown = false;
static menu::MenuMovie g_movie;
static menu::VideoTexture g_videoTexture;

static void showBackdrop(vr::IVROverlay *overlay, IDirect3DDevice9 *device, const vr::HmdMatrix34_t &panel)
{
    if (g_backdrop == vr::k_ulOverlayHandleInvalid)
    {
        if (overlay->CreateOverlay("P2VRMenuBackdrop", "Portal 2 VR Complete menu background", &g_backdrop) != vr::VROverlayError_None)
            return;
        overlay->SetOverlaySortOrder(g_backdrop, 1);        // under every part of the menu
        overlay->SetOverlayWidthInMeters(g_backdrop, 9.f);
        overlay->SetOverlayCurvature(g_backdrop, 0.3f);
        overlay->SetOverlayInputMethod(g_backdrop, vr::VROverlayInputMethod_None);
    }

    auto still = [&](menu::Picture picture) {
        g_movie.close();
        if (picture.rgba.empty()) picture = menu::chamberBackdrop();
        overlay->ClearOverlayTexture(g_backdrop);
        overlay->SetOverlayRaw(g_backdrop, picture.rgba.data(), picture.width, picture.height, 4);
        overlay->ShowOverlay(g_backdrop);
    };

    static double shownAt = 0;
    static bool waiting = false;        // for the game to write config.cfg
    if (!g_backdropShown)
    {
        g_backdropShown = true;
        menu::Picture own;
        waiting = !menu::loadTga("VR\\menu_background.tga", own);
        if (!waiting)
            still(own);
        shownAt = nowSeconds();
    }
    if (waiting && nowSeconds() - shownAt > 0.3)
    {
        waiting = false;
        const int act = menu::menuAct();
        const std::string path = "portal2\\media\\menu_act0" + std::to_string(act) + ".bik";
#ifdef P2VR_PANEL_STATS
        modLog("menu", "stat: menu video, act " + std::to_string(act) + " (as recorded by the game)");
#endif
        if (g_movie.open(path))
            overlay->ClearOverlayTexture(g_backdrop);
        else
        {
            modLog("menu", "warning: menu video not available: " + path + " (" + g_movie.error() + ")");
            still(menu::Picture());
        }
    }

    vr::HmdMatrix34_t m = panel;
    for (int k = 0; k < 3; ++k) m.m[k][3] -= m.m[k][2] * 2.f;       // two metres behind the menu
    overlay->SetOverlayTransformAbsolute(g_backdrop, vr::VRCompositor()->GetTrackingSpace(), &m);

    static menu::Picture frame;
    if (g_movie.step(frame))
    {
        const vr::Texture_t *shared = g_videoTexture.upload(device, frame);
        const vr::EVROverlayError error = shared ? overlay->SetOverlayTexture(g_backdrop, shared)
                                                 : vr::VROverlayError_InvalidTexture;
        if (error == vr::VROverlayError_None)
            overlay->ShowOverlay(g_backdrop);
        else
        {
            modLog("menu", "error: menu video texture refused (error " + std::to_string((int)error) + ")");
            still(menu::Picture());
        }
    }
}

void VR::HideSettingsLayers()
{
    hideAssembly(m_Overlay);
    if (g_backdrop != vr::k_ulOverlayHandleInvalid)
        m_Overlay->HideOverlay(g_backdrop);
    g_backdropShown = false;
    g_movie.close();
    for (int l = 0; l < kSettingsLayerCount; ++l)
        HideSettingsLayer(l, false);
    m_SettingsVisible = m_SettingsHovered = false;
    HideMenuLaser();
}

// Where the panel (and the tab) is placed: in front of the head, taken when the menu is opened.
void VR::RepositionSettingsPanel()
{
    const vr::HmdMatrix34_t &hmd = m_Poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking;
    const auto space = vr::VRCompositor()->GetTrackingSpace();

    m_SettingsSpace = space;
    m_SettingsPose = placeInFront(hmd, kPanelSideAngleDeg, std::clamp(m_MenuDistance, 0.8f, 2.5f), kPanelDrop, true);

    // Every layer sits at the panel's pose plus its own offset, and an overlay keeps the position it was last given.
    // Reopening the panel only re-sends the pictures that changed (see PrepareSettingsLayers), so the other layers
    // have to be moved along here. Otherwise they stay where the panel was the last time while the re-sent ones
    // appear at the new place, and pieces of the panel end up misaligned on top of each other.
    PlaceSettingsLayers();

    vr::HmdMatrix34_t tab = placeInFront(hmd, kTabSideAngleDeg, kTabDistance, kTabDrop);
    for (int i = 0; i < 2; ++i)
        m_Overlay->SetOverlayTransformAbsolute(m_TabHandles[i], space, &tab);
}

void VR::PlaceSettingsLayers()
{
    for (int l = 0; l < kSettingsLayerCount; ++l)
    {
        const menu::SettingsPanel::Layer &layer = m_SettingsPanel->layer(l);
        if (layer.w <= 0) continue;                      // never drawn yet: it is placed when its picture is sent
        for (int b = 0; b < 2; ++b)
            if (m_SettingsHandles[l][b] != vr::k_ulOverlayHandleInvalid)
                placeLayer(m_Overlay, m_SettingsHandles[l][b], m_SettingsSpace, m_SettingsPose, layer, layerTier(l),
                           restingSlide(m_Slide), m_SettingsPanel->navigationDirection());
    }
}

// Takes the overlay that shows the waiting screen on the left out of its layer, to move it to the middle, and notes
// where the parts of the screen being closed are.
void VR::BeginReturn()
{
    constexpr int wing = menu::SettingsPanel::kLayerPrevious;
    for (int l = 0; l < kSettingsLayerCount; ++l)
    {
        if (m_SettingsPanel->layer(l).plane != 0 || !m_SettingsShown[l]) continue;
        LeavingLayer leaving = { m_SettingsHandles[l][m_SettingsFront[l]], {} };
        vr::ETrackingUniverseOrigin origin;
        if (m_Overlay->GetOverlayTransformAbsolute(leaving.handle, &origin, &leaving.at) == vr::VROverlayError_None)
            g_leaving.push_back(leaving);
    }

    if (!m_SettingsShown[wing]) return;         // not up yet: the screen being closed just fades
    if (g_return == vr::k_ulOverlayHandleInvalid)
    {
        if (m_Overlay->CreateOverlay("P2VRSettingsSpare", "Portal 2 VR Complete Settings", &g_return) != vr::VROverlayError_None)
        {
            g_return = vr::k_ulOverlayHandleInvalid;
            return;
        }
        m_Overlay->SetOverlayInputMethod(g_return, vr::VROverlayInputMethod_None);
    }
    // the spare takes its place in the layer, and gets the next picture of the left wing
    vr::VROverlayHandle_t &slot = m_SettingsHandles[wing][m_SettingsFront[wing]];
    std::swap(slot, g_return);
    m_Overlay->HideOverlay(slot);
    m_Overlay->SetOverlaySortOrder(slot, 20 + layerTier(wing));
    m_Overlay->SetOverlayColor(slot, kWaitingLight, kWaitingLight, kWaitingLight);
    m_SettingsShown[wing] = false;
    m_SettingsUploaded[wing] = false;
    m_SettingsPanel->layer(wing).pixels = true;

    m_Overlay->SetOverlaySortOrder(g_return, 31);
    m_Overlay->SetOverlayAlpha(g_return, 1.f);
    g_returnShown = true;
}

// Going to another screen: it slides in once all of its pictures have arrived, so no half-drawn menu is seen.
void VR::AnimateSettingsPanel()
{
    const double now = nowSeconds();
    if (m_NavSeen != m_SettingsPanel->navigation())
    {
        m_NavSeen = m_SettingsPanel->navigation();
        m_NavWaiting = now;
        m_NavStart = 0;

        const menu::SettingsPanel::Screen screen = m_SettingsPanel->screen();
        hideAssembly(m_Overlay);
        g_flips = 0;
        const bool deeperNow = m_SettingsPanel->navigationDirection() > 0;
        const bool opening = g_lastScreen == menu::SettingsPanel::Screen::Main && screen != g_lastScreen && deeperNow;
        g_disassembling = g_lastScreen != menu::SettingsPanel::Screen::Main && screen == menu::SettingsPanel::Screen::Main && !deeperNow
                          && m_VrMenu == GameMenu::Main;
        g_assembling = m_VrMenu == GameMenu::Main && (opening || g_disassembling);
        g_returning = !g_assembling && !deeperNow;
        if (g_assembling || g_returning)        // nothing to wait for: they start from pictures we already have
        {
            m_NavWaiting = 0;
            m_NavStart = now;
        }
        g_newStale = true;
        g_holding = !g_assembling && !g_returning;
        g_holdShown = false;
        g_lastScreen = screen;

        if (g_assembling || g_returning)        // nothing of the help panel on the right stays behind
            for (int l = 0; l < kSettingsLayerCount; ++l)
            {
                if (m_SettingsPanel->layer(l).plane <= 0) continue;
                LeavingLayer help = { m_SettingsHandles[l][m_SettingsFront[l]], {} };
                if ((g_disassembling || g_returning) && m_SettingsShown[l]
                    && m_Overlay->GetOverlayTransformAbsolute(help.handle, &g_helpSpace, &help.at) == vr::VROverlayError_None)
                {
                    g_helpLeaving.push_back(help);      // it moves out instead of vanishing
                    g_helpLeftAt = now;
                    m_SettingsShown[l] = false;         // no longer the panel's to show or hide
                }
                else
                    HideSettingsLayer(l, false);
            }
        if (g_returning)
            BeginReturn();
    }
    if (m_NavWaiting == 0 && m_NavStart == 0) return;

    if (m_NavWaiting != 0)
    {
        bool pending = false;
        for (int l = 0; l < kSettingsLayerCount; ++l)
            if (m_SettingsPanel->layer(l).visible && m_SettingsPanel->layer(l).pixels) pending = true;
        if (!pending || now - m_NavWaiting > 0.6)
        {
            m_NavWaiting = 0;
            m_NavStart = now;
        }
    }
    const double seconds = g_assembling ? kAssembleSeconds : kSlideSeconds;
    m_Slide = m_NavStart == 0 ? 0.f : (float)std::clamp((now - m_NavStart) / seconds, 0.0, 1.0);
    if (!(g_returning && m_Slide < 1.f)) PlaceSettingsLayers();    // the screen being closed keeps its old layout

    // the tiles (or the returning screen) stay up until the real layers have all been sent
    bool handOver = true;
    if ((g_assembling || g_returning) && m_NavStart != 0 && m_Slide >= 1.f && now - m_NavStart < seconds + 1.0)
        for (int l = 0; l < kSettingsLayerCount; ++l)
            if (m_SettingsPanel->layer(l).visible && m_SettingsPanel->layer(l).pixels) handOver = false;

    if (g_returning && m_NavStart != 0 && m_Slide >= 1.f && handOver)
        hideAssembly(m_Overlay);

    if (g_holding)
    {
        IDirect3DDevice9 *device = nullptr;
        if (!g_holdShown && m_NavStart == 0)
        {
            g_holdShown = true;
            if (m_D9LeftEyeSurface && FAILED(m_D9LeftEyeSurface->GetDevice(&device))) device = nullptr;
            if (!showAssembly(m_Overlay, device, m_SettingsSpace, m_SettingsPose, g_oldScreen, g_oldScreen, 0.f, false))
                hideAssembly(m_Overlay);
            if (device) device->Release();
        }
        else if (m_NavStart != 0)
        {
            hideAssembly(m_Overlay);        // the left panel takes its place
        }
    }

    if (g_assembling && m_NavStart != 0)
    {
        if (m_Slide < 1.f || !handOver)
        {
            // Portal 2's own sound for this, as the tiles turn
            if (g_flips < kFlips && now - m_NavStart >= g_flips * kFlipGap)
            {
                m_Vgui.PlayUiSound("UI/ui_menu_flip_single_01.wav");
                ++g_flips;
            }
            static float drawn = 0.f;           // how far along the picture that is up is
            const bool redraw = g_newStale || m_Slide < 1.f || drawn < 1.f;
            drawn = m_Slide;
            if (g_newStale) m_SettingsPanel->compose(g_newScreen);
            g_newStale = false;
            IDirect3DDevice9 *device = nullptr;
            if (m_D9LeftEyeSurface && FAILED(m_D9LeftEyeSurface->GetDevice(&device))) device = nullptr;
            if (redraw && !showAssembly(m_Overlay, device, m_SettingsSpace, m_SettingsPose, g_oldScreen, g_newScreen,
                                        m_Slide, g_disassembling))
            {
                static int unavailable = 0;          // could repeat every frame of a transition
                if (++unavailable <= 10) modLog("menu", "warning: menu transition not available");
                hideAssembly(m_Overlay);
            }
            if (device) device->Release();
        }
        else
            hideAssembly(m_Overlay);
    }

    const bool deeper = m_SettingsPanel->navigationDirection() > 0;
    for (int l = 0; l < kSettingsLayerCount; ++l)
    {
        const int plane = m_SettingsPanel->layer(l).plane;
        if (plane > 0) continue;
        // the left panel is the screen being left: opaque while it moves over there
        const float alpha = m_NavStart == 0 ? 0.f : (plane < 0 && deeper) ? 1.f
                            : g_assembling || g_returning ? 0.f : m_Slide;       // false again once the pictures are gone
        for (int b = 0; b < 2; ++b)
            if (m_SettingsHandles[l][b] != vr::k_ulOverlayHandleInvalid)
                m_Overlay->SetOverlayAlpha(m_SettingsHandles[l][b], alpha);
    }
    if (g_returning && m_NavStart != 0)     // after the alphas: the screen being closed fades by itself
        moveReturning(m_Overlay, m_SettingsSpace, m_SettingsPose, m_Slide);
    moveHelpLeaving(m_Overlay, m_SettingsSpace, m_SettingsPose, now);    // last: PlaceSettingsLayers put it back
    if (m_Slide >= 1.f && handOver) m_NavStart = 0;
}

void VR::InitMenuLaser()
{
    std::vector<uint8_t> beam(4 * 64 * 4), dot(32 * 32 * 4);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 4; ++x)
        {
            uint8_t *p = &beam[(y * 4 + x) * 4];
            p[0] = p[1] = p[2] = 255;
            p[3] = (uint8_t)(70 + y * 2);                 // row 0 is the far end, the faintest
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
        {
            const float dx = (x + 0.5f) / 16 - 1, dy = (y + 0.5f) / 16 - 1, r = sqrtf(dx * dx + dy * dy);
            uint8_t *p = &dot[(y * 32 + x) * 4];
            p[0] = p[1] = p[2] = r < 0.65f ? 255 : 30;
            p[3] = r < 0.9f ? 255 : 0;
        }
    m_Overlay->CreateOverlay("P2VRMenuLaser", "Portal 2 VR Complete menu laser", &m_LaserHandle);
    m_Overlay->SetOverlayRaw(m_LaserHandle, beam.data(), 4, 64, 4);
    m_Overlay->SetOverlaySortOrder(m_LaserHandle, 40);
    m_Overlay->CreateOverlay("P2VRMenuLaserDot", "Portal 2 VR Complete menu pointer", &m_LaserDotHandle);
    m_Overlay->SetOverlayRaw(m_LaserDotHandle, dot.data(), 32, 32, 4);
    m_Overlay->SetOverlaySortOrder(m_LaserDotHandle, 41);
    m_Overlay->SetOverlayWidthInMeters(m_LaserDotHandle, 0.014f);
}

// A beam from the controller to the panel, turned so that it faces the head, and a dot where it lands.
void VR::ShowMenuLaser(const float origin[3], const float direction[3], float length)
{
    const vr::HmdMatrix34_t &hmd = m_Poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking;
    float centre[3], toHead[3], right[3], normal[3];
    for (int i = 0; i < 3; ++i)
    {
        centre[i] = origin[i] + direction[i] * length / 2;
        toHead[i] = hmd.m[i][3] - centre[i];
    }
    auto cross = [](const float a[3], const float b[3], float out[3]) {
        out[0] = a[1] * b[2] - a[2] * b[1];
        out[1] = a[2] * b[0] - a[0] * b[2];
        out[2] = a[0] * b[1] - a[1] * b[0];
    };
    cross(direction, toHead, right);
    const float size = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (size < 1e-4f || length < 0.01f) return HideMenuLaser();
    for (float &value : right) value /= size;
    cross(right, direction, normal);

    vr::HmdMatrix34_t beam, dot = m_SettingsPose;
    for (int i = 0; i < 3; ++i)
    {
        beam.m[i][0] = right[i];
        beam.m[i][1] = direction[i];
        beam.m[i][2] = normal[i];
        beam.m[i][3] = centre[i];
        // the dot lies flat towards the head, just in front of what it points at
        dot.m[i][3] = origin[i] + direction[i] * (length - 0.008f);
    }
    constexpr float width = 0.004f;
    m_Overlay->SetOverlayWidthInMeters(m_LaserHandle, width);
    m_Overlay->SetOverlayTexelAspect(m_LaserHandle, width * 16.f / length);     // makes it `length` long
    m_Overlay->SetOverlayTransformAbsolute(m_LaserHandle, m_SettingsSpace, &beam);
    m_Overlay->SetOverlayTransformAbsolute(m_LaserDotHandle, m_SettingsSpace, &dot);
    m_Overlay->ShowOverlay(m_LaserHandle);
    m_Overlay->ShowOverlay(m_LaserDotHandle);
}

void VR::HideMenuLaser()
{
    if (m_LaserHandle != vr::k_ulOverlayHandleInvalid) m_Overlay->HideOverlay(m_LaserHandle);
    if (m_LaserDotHandle != vr::k_ulOverlayHandleInvalid) m_Overlay->HideOverlay(m_LaserDotHandle);
}

void VR::HideSettingsOverlays()
{
    HideSettingsLayers();
    for (int i = 0; i < 2; ++i)
        m_Overlay->HideOverlay(m_TabHandles[i]);
    m_TabVisible = m_TabHot = false;
}

// Sends the pictures that changed to SteamVR and shows / hides the layers.
//  - Pointing at things changes no picture, so while the panel is just being used nothing is uploaded at all;
//    a value change uploads that one row, a page change the rows, hints and tab names of the new page.
//  - A new panel needs a few MB at once. That is spread over a few frames (kUploadBytesPerFrame) so no single frame stalls.
//  - A layer is shown only once its picture is up. A new picture for a visible buffered layer goes into the hidden
//    copy, which is shown just before the other one is hidden, so there is never a frame without it.
//  - A refused upload is never shown (the overlay would hold an older picture) and is tried again every 0.2 s.
//    Overlays are never destroyed or re-made while the game runs (see InitSettingsPanel).
void VR::UploadSettingsLayers()
{
    // Each send holds up the game for a moment, so only a little goes out per frame: first what is on screen,
    // then the pictures for later (pointed-at rows, help texts) one at a time.
    constexpr size_t kUploadBytesPerFrame = 1000000;
    size_t sent = 0;

    // Every send holds the game up for a moment, which shows as a stutter in anything that is moving. So while the
    // tiles turn nothing is sent (the layers are not to be seen yet), and while a screen slides, only what is seen.
    if ((g_assembling || g_returning) && m_NavStart != 0 && m_Slide < 1.f) return;
    const bool moving = m_NavWaiting != 0 || m_NavStart != 0;
    const bool hurry = m_NavWaiting != 0 || ((g_assembling || g_returning) && m_NavStart != 0);     // someone is waiting for these

    for (int turn = 0; turn < 2 * kSettingsLayerCount; ++turn)
    {
        const int l = turn % kSettingsLayerCount;
        const bool later = turn >= kSettingsLayerCount;
        menu::SettingsPanel::Layer &layer = m_SettingsPanel->layer(l);
        if (!layer.pixels || layer.visible == later) continue;
        if (later && (sent > 0 || moving)) break;

        // a picture that is already up is replaced at most ~7 times a second, whatever the panel asks for
        if (((m_SettingsUploaded[l] && !hurry) || m_SettingsFails[l] > 0) && nowSeconds() - m_SettingsLastUpload[l] < 0.2) continue;

        const size_t bytes = layer.canvas.byteSize();
        if (sent > 0 && sent + bytes > kUploadBytesPerFrame) continue;      // next frame

        const int copies = layer.buffered ? 2 : 1;
        const int back = copies == 2 && m_SettingsUploaded[l] ? 1 - m_SettingsFront[l] : m_SettingsFront[l];
        const vr::VROverlayHandle_t h = m_SettingsHandles[l][back];
        placeLayer(m_Overlay, h, m_SettingsSpace, m_SettingsPose, layer, layerTier(l), restingSlide(m_Slide), m_SettingsPanel->navigationDirection());
#ifdef P2VR_PANEL_STATS
        const double t0 = nowSeconds();
#endif
        const vr::EVROverlayError err = sendPicture(m_Overlay, h, layer.canvas);
        g_drainUntil[l][back] = nowSeconds() + 1.5;
#ifdef P2VR_PANEL_STATS
        const double ms = (nowSeconds() - t0) * 1000.0;
        if (ms > g_maxUploadMs) g_maxUploadMs = ms;
        if (ms > 15.0)
            modLog("menu", "stat: slow upload, layer " + std::to_string(l) + " took " + std::to_string((int)ms) + " ms");
#endif
        if (err != vr::VROverlayError_None)
        {
            ++m_SettingsFails[l];
            m_SettingsLastUpload[l] = nowSeconds();          // try again in 0.2 s, not every frame
            static int refused = 0;
            if (++refused <= 20 || refused % 200 == 0)
                modLog("menu", "error: SteamVR refused layer " + std::to_string(l) + " (error " + std::to_string((int)err) + "), refusals so far " + std::to_string(refused));
            continue;
        }
        m_SettingsFails[l] = 0;
        m_SettingsLastUpload[l] = nowSeconds();
        sent += bytes;
#ifdef P2VR_PANEL_STATS
        ++g_uploads;
        if (++g_uploadsTotal % 100 == 0)
            modLog("menu", "stat: uploads so far " + std::to_string(g_uploadsTotal) + ", slowest " + std::to_string((int)g_maxUploadMs) + " ms, image events read " + std::to_string(g_imageEvents) + ", slowest panel update " + msText(g_maxUpdateMs) + " ms");
#endif
        layer.pixels = false;

        if (copies == 2 && m_SettingsUploaded[l] && m_SettingsShown[l])
        {
            m_Overlay->ShowOverlay(h);
            m_Overlay->HideOverlay(m_SettingsHandles[l][m_SettingsFront[l]]);
        }
        m_SettingsFront[l] = back;
        m_SettingsUploaded[l] = true;
    }

    for (int l = 0; l < kSettingsLayerCount; ++l)
    {
        const bool want = m_SettingsPanel->layer(l).visible && m_SettingsUploaded[l];
        if (want == m_SettingsShown[l]) continue;
        if (want)
            m_Overlay->ShowOverlay(m_SettingsHandles[l][m_SettingsFront[l]]);
        else
            for (int b = 0; b < 2; ++b)
                if (m_SettingsHandles[l][b] != vr::k_ulOverlayHandleInvalid) m_Overlay->HideOverlay(m_SettingsHandles[l][b]);
        m_SettingsShown[l] = want;
    }
}

// Looks which of Portal 2's menus is up. Once per frame on the game thread, before anything asks MenuWanted.
void VR::ObserveMenus()
{
    const bool cursor = m_Game->m_VguiSurface->IsCursorVisible();
    m_GameMenu = cursor ? m_Vgui.MenuShown(m_Game->m_EngineClient->IsInGame()) : GameMenu::None;

    // "Portal 2 menu" holds until a level is played, or is left for the main menu
    static GameMenu lastMenu = GameMenu::None;
    if (!cursor || (m_GameMenu == GameMenu::Main && lastMenu == GameMenu::Pause))
        m_MenuClassic = false;
    if (m_GameMenu != GameMenu::None || !cursor)
        lastMenu = m_GameMenu;
}

// The VR menu that takes over from the Portal 2 menu on screen, or None.
GameMenu VR::MenuWanted() const
{
    if (!m_IsVREnabled || !m_SettingsPanel || m_MenuClassic)
        return GameMenu::None;
    // the setting is only looked at when a menu opens, so switching it off does not pull the menu away mid-click
    if (m_VrMenu == GameMenu::None && !m_PauseMenuVR)
        return GameMenu::None;
    return m_GameMenu;
}

void VR::PlayMenuCue()
{
    using Cue = menu::SettingsPanel::Cue;
    // Portal 2's own menu sounds, each with a tap in the hand that is pointing: light when moving onto
    // something, firmer when choosing it.
    switch (m_SettingsPanel->takeCue())
    {
    case Cue::Focus: m_Vgui.PlayUiSound("UI/menu_focus.wav"); MenuPulse(m_MenuHand, 0.01f, 0.16f); break;
    case Cue::Accept: m_Vgui.PlayUiSound("UI/menu_accept.wav"); MenuPulse(m_MenuHand, 0.055f, 0.74f); break;
    case Cue::Back: m_Vgui.PlayUiSound("UI/menu_back.wav"); MenuPulse(m_MenuHand, 0.045f, 0.55f); break;
    case Cue::Invalid: m_Vgui.PlayUiSound("UI/menu_invalid.wav"); MenuPulse(m_MenuHand, 0.055f, 0.28f); break;
    case Cue::None: break;
    }
}

void VR::SetVrMenu(GameMenu menu)
{
    if (menu == m_VrMenu)
        return;
    const bool wasPause = m_VrMenu == GameMenu::Pause;
    m_VrMenu = menu;
    HideSettingsOverlays();
    m_SettingsPanel->pointerLeave();
    if (menu == GameMenu::Pause)
    {
        m_SettingsPanel->openPauseMenu();
        m_PauseHeadAnchor = m_HmdPosRelative;
    }
    else if (menu == GameMenu::Main)
        m_SettingsPanel->openMainMenu();
    else
        m_SettingsPanel->openSettings();
    m_SettingsOpen = menu != GameMenu::None;    // shown (and placed in front of you) by UpdateSettingsPanel
    m_PanelLostSince = 0;
    // dim the paused world behind the menu; overlays are not dimmed
    if (wasPause || menu == GameMenu::Pause)
        vr::VRCompositor()->FadeToColor(0.2f, 0.f, 0.f, 0.f, menu == GameMenu::Pause ? 0.45f : 0.f, false);
}

// The game may start with the headset on the desk or facing the other way. A menu that stays out of view for a
// moment is moved back in front of you.
void VR::FollowSettingsPanel()
{
    const vr::HmdMatrix34_t &hmd = m_Poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking;
    const float dx = m_SettingsPose.m[0][3] - hmd.m[0][3], dz = m_SettingsPose.m[2][3] - hmd.m[2][3];
    const float dy = m_SettingsPose.m[1][3] - hmd.m[1][3];
    const float flat = sqrtf(dx * dx + dz * dz);
    const float fx = -hmd.m[0][2], fz = -hmd.m[2][2];
    const float length = sqrtf(fx * fx + fz * fz);
    const float facing = flat > 0.01f && length > 0.01f ? (dx * fx + dz * fz) / (flat * length) : 1.f;
    const float wanted = std::clamp(m_MenuDistance, 0.8f, 2.5f);

    const bool lost = facing < 0.5f                             // more than 60 degrees to the side
        || fabsf(flat - wanted) > 0.7f || fabsf(dy) > 0.7f;    // walked away, or the headset was picked up
    if (!lost || m_SettingsHovered) { m_PanelLostSince = 0; return; }
    if (m_PanelLostSince == 0) m_PanelLostSince = nowSeconds();
    else if (nowSeconds() - m_PanelLostSince > 1.2)
    {
        RepositionSettingsPanel();
        m_PanelLostSince = 0;
    }
}

// Called every frame. `menuOpen` = one of the game's menus is up.
void VR::UpdateSettingsPanel(bool menuOpen)
{
    if (!m_SettingsPanel) return;

    // second half of leaving a level
    if (m_ExitSteps > 0 && --m_ExitSteps == 0)
        m_Game->ClientCmd_Unrestricted("gameui_activate");

    auto *host = static_cast<VRSettingsHost *>(m_SettingsHost);

    // Read (and drop) the events SteamVR sends back for the pictures, about 20 times a second. The background is
    // read by the pointer code while it is hovered, and the tab while it is hot.
    static double lastDrain = 0;
    if (nowSeconds() - lastDrain > 0.05)
    {
        lastDrain = nowSeconds();
        const double now = lastDrain;
        for (int l = 0; l < kSettingsLayerCount; ++l)
            for (int b = 0; b < 2; ++b)
                if (now < g_drainUntil[l][b])
                    drainImageEvents(m_Overlay, m_SettingsHandles[l][b]);
        for (int i = 0; i < 2; ++i)
            if (now < g_drainUntil[menu::SettingsPanel::kLayerCount + i][0] && !m_TabHot)
                drainImageEvents(m_Overlay, m_TabHandles[i]);
    }

    if (m_SettingsReload.exchange(false))
        m_SettingsPanel->invalidate();

    SetVrMenu(menuOpen ? MenuWanted() : GameMenu::None);
    m_TabToMenu = m_MenuClassic && m_GameMenu != GameMenu::None;   // only where the VR menu can take over
    DrawSettingsTab();

    host->flush(!menuOpen);     // when the menu closes make sure nothing is left unsaved

    if (!menuOpen || m_Vgui.Loading())      // loading screens get no VR SETTINGS tab
    {
        if (m_SettingsVisible || m_TabVisible || m_SettingsOpen)
        {
            HideSettingsOverlays();
            m_SettingsPanel->pointerLeave();
            m_SettingsOpen = false;
        }
        return;
    }

    if (!m_SettingsOpen)
    {
        if (m_SettingsVisible)
        {
            HideSettingsLayers();
            m_SettingsPanel->pointerLeave();
        }
        if (!m_TabVisible)
        {
            RepositionSettingsPanel();
            m_TabHot = false;
            m_Overlay->ShowOverlay(m_TabHandles[0]);
            m_Overlay->HideOverlay(m_TabHandles[1]);
            m_TabVisible = true;
        }
        return;
    }

    // the panel is open
    if (m_TabVisible)
    {
        for (int i = 0; i < 2; ++i) m_Overlay->HideOverlay(m_TabHandles[i]);
        m_TabVisible = m_TabHot = false;
    }

    if (!m_SettingsVisible)
    {
        RepositionSettingsPanel();
        PrepareSettingsLayers();
        m_SettingsVisible = true;
        // a menu that just opened does not slide
        m_NavSeen = m_SettingsPanel->navigation();
        g_lastScreen = m_SettingsPanel->screen();    // not the screen the menu was closed on last time
        m_NavWaiting = m_NavStart = 0;
        m_Slide = 1.f;
        for (int l = 0; l < kSettingsLayerCount; ++l)
            for (int b = 0; b < 2; ++b)
                if (m_SettingsHandles[l][b] != vr::k_ulOverlayHandleInvalid)
                    m_Overlay->SetOverlayAlpha(m_SettingsHandles[l][b], 1.f);
        PlaceSettingsLayers();
        m_TriggerDown[0] = m_TriggerDown[1] = true;
        m_PressedPrevious = false;
    }
    else if (m_VrMenu != GameMenu::None)
        FollowSettingsPanel();

    m_SettingsPanel->tick(nowSeconds());
#ifdef P2VR_PANEL_STATS
    const double updateStart = nowSeconds();
#endif
    // Both animations start from the screen being left, so keep its picture before it is redrawn.
    if (m_NavSeen != m_SettingsPanel->navigation())
        m_SettingsPanel->compose(g_oldScreen);
    if (m_SettingsPanel->update()) g_newStale = true;
#ifdef P2VR_PANEL_STATS
    const double updateMs = (nowSeconds() - updateStart) * 1000.0;
    if (updateMs > g_maxUpdateMs) g_maxUpdateMs = updateMs;
    static int slowUpdates = 0;
    if (updateMs > 5.0 && ++slowUpdates <= 20)
        modLog("menu", "stat: slow panel update, " + msText(updateMs) + " ms");
#endif
    AnimateSettingsPanel();         // hides a new screen before its first picture is sent
    UploadSettingsLayers();
    PlayMenuCue();
    if (m_VrMenu == GameMenu::Main)
    {
        // The game saves the act only now and then; have it write config.cfg so we read what its own menu uses.
        if (!g_backdropShown)
            m_Game->ClientCmd_Unrestricted("host_writeconfig");
        IDirect3DDevice9 *device = nullptr;
        if (m_D9LeftEyeSurface && FAILED(m_D9LeftEyeSurface->GetDevice(&device))) device = nullptr;
        showBackdrop(m_Overlay, device, m_SettingsPose);
        if (device) device->Release();
    }
}

// Returns true when the settings tab / panel is using the controllers (the menu below then ignores them).
bool VR::ProcessSettingsInput()
{
    if (!m_SettingsPanel) return false;

    auto pointingAt = [&](vr::VROverlayHandle_t h) {
        return CheckOverlayIntersectionForController(h, vr::TrackedControllerRole_LeftHand) ||
               CheckOverlayIntersectionForController(h, vr::TrackedControllerRole_RightHand);
    };

    if (m_SettingsOpen)
    {
        if (!m_SettingsVisible) return true;        // opens this frame

        // The menu button (Y / left B) or B goes one screen back. On the first screen it closes the menu.
        const bool menuButton = PressedDigitalAction(m_MenuBack, true) || PressedDigitalAction(m_Pause, true);
        if (menuButton)
        {
            if (!m_SettingsPanel->back())
            {
                if (m_VrMenu == GameMenu::Pause) m_SettingsHost->action("resume");
                else if (m_VrMenu == GameMenu::None) m_SettingsOpen = false;     // opened from the tab
            }
            PlayMenuCue();
        }
        // the left stick switches between the settings tabs
        if (PressedDigitalAction(m_MenuLeft, true)) m_SettingsPanel->setPage(m_SettingsPanel->page() - 1);
        if (PressedDigitalAction(m_MenuRight, true)) m_SettingsPanel->setPage(m_SettingsPanel->page() + 1);

        // SteamVR's own laser stays off: while it is on an overlay the controller buttons do not reach the game.
        m_Overlay->SetOverlayFlag(m_MainMenuHandle, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, false);

        using P = menu::SettingsPanel;
        const menu::Plane middle = middlePlane(m_SettingsPose);
        const menu::Plane left = menu::wingPlane(middle, -1, kPanelWidthMeters, kPrevWidthMeters, kWingGapMeters, kWingAngleDeg);
        const float leftHeight = kPrevWidthMeters * P::kPrevHeight / P::kPrevWidth;

        bool held[2], clicked[2];
        for (int hand = 0; hand < 2; ++hand)
        {
            held[hand] = TriggerHeld(hand);
            clicked[hand] = held[hand] && !m_TriggerDown[hand];
            m_TriggerDown[hand] = held[hand];
        }
        if (clicked[0] != clicked[1]) m_MenuHand = clicked[0] ? 0 : 1;

        struct Aim { bool middle = false, left = false; float u = 0, v = 0, distance = 0, origin[3], direction[3]; };
        auto aimOf = [&](int hand) {
            Aim a;
            if (!ControllerRay(hand ? vr::TrackedControllerRole_RightHand : vr::TrackedControllerRole_LeftHand, a.origin, a.direction))
                return a;
            // Smooth out the tremble of the hand: small movements are damped, real ones are followed at once.
            float *s = m_Aim[hand];
            float moved = 0;
            for (int i = 0; i < 3; ++i) moved += (a.direction[i] - s[3 + i]) * (a.direction[i] - s[3 + i]);
            const float follow = std::clamp(sqrtf(moved) / 0.05f, 0.12f, 1.f);      // 0.05 is about 3 degrees
            float length = 0;
            for (int i = 0; i < 3; ++i)
            {
                s[i] += (a.origin[i] - s[i]) * follow;
                s[3 + i] += (a.direction[i] - s[3 + i]) * follow;
                length += s[3 + i] * s[3 + i];
            }
            length = sqrtf(length);
            for (int i = 0; i < 3; ++i)
            {
                a.origin[i] = s[i];
                a.direction[i] = s[3 + i] /= length;
            }
            a.middle = menu::rayOnPlane(middle, kPanelWidthMeters, kPanelHeightMeters, a.origin, a.direction, a.u, a.v, a.distance);
            if (!a.middle && m_SettingsPanel->hasPrevious())
            {
                float u, v;
                a.left = menu::rayOnPlane(left, kPrevWidthMeters, leftHeight, a.origin, a.direction, u, v, a.distance);
            }
            return a;
        };
        // The pointer stays with the hand that clicked last, also while it points past the menu; the other hand
        // takes over by pulling its trigger. Only a controller that is off or lost hands it over by itself.
        float origin[3], direction[3];
        if (!ControllerRay(m_MenuHand ? vr::TrackedControllerRole_RightHand : vr::TrackedControllerRole_LeftHand, origin, direction)
            && ControllerRay(m_MenuHand ? vr::TrackedControllerRole_LeftHand : vr::TrackedControllerRole_RightHand, origin, direction))
            m_MenuHand = 1 - m_MenuHand;
        const Aim aim = aimOf(m_MenuHand);

        const bool sliding = m_NavWaiting != 0 || m_NavStart != 0;
        m_SettingsHovered = aim.middle || aim.left;
        if (m_SettingsHovered) ShowMenuLaser(aim.origin, aim.direction, aim.distance);
        else HideMenuLaser();

        if (aim.middle) m_SettingsPanel->pointerMove(aim.u * P::kWidth, aim.v * P::kHeight);
        else m_SettingsPanel->pointerLeave();

        const bool down = clicked[m_MenuHand];
        const bool up = !held[m_MenuHand];
        if (down && !sliding)
        {
            if (aim.middle) m_SettingsPanel->pointerDown();
            m_PressedPrevious = aim.left;
        }
        if (up)
        {
            // releasing is the click: a trigger still down when the menu closes would fire a portal
            m_SettingsPanel->pointerUp();
            if (m_PressedPrevious && aim.left) m_SettingsPanel->back();
            m_PressedPrevious = false;
        }
        PlayMenuCue();
        return true;
    }

    if (!m_TabVisible) return false;

    const bool hot = pointingAt(m_TabHandles[m_TabHot ? 1 : 0]);
    if (hot != m_TabHot)
    {
        // show the other picture first, then hide this one: no flicker
        if (hot)
        {
            m_Vgui.PlayUiSound("UI/menu_focus.wav");
            m_MenuHand = CheckOverlayIntersectionForController(m_TabHandles[0], vr::TrackedControllerRole_RightHand) ? 1 : 0;
            MenuPulse(m_MenuHand, 0.01f, 0.16f);
        }
        m_Overlay->ShowOverlay(m_TabHandles[hot ? 1 : 0]);
        m_Overlay->HideOverlay(m_TabHandles[hot ? 0 : 1]);
        m_TabHot = hot;
    }
    for (int i = 0; i < 2; ++i)
        m_Overlay->SetOverlayFlag(m_TabHandles[i], vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, hot);
    if (!hot) return false;

    m_Overlay->SetOverlayFlag(m_MainMenuHandle, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, false);
    vr::VREvent_t ev;
    for (int i = 0; i < 2; ++i)
    {
        while (m_Overlay->PollNextOverlayEvent(m_TabHandles[i], &ev, sizeof(ev)))
        {
            if (ev.eventType == vr::VREvent_MouseButtonDown)
            {
                if (m_TabToMenu)
                    m_MenuClassic = false;          // the VR menu comes back by itself
                else
                    m_SettingsOpen = true;
                m_Vgui.PlayUiSound("UI/menu_accept.wav");
                MenuPulse(m_MenuHand, 0.055f, 0.74f);
            }
        }
    }
    return true;
}
