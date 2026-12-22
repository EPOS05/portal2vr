// Glue between the in-game VR settings panel (menu/settings_panel.*) and the rest of the mod:
// the SteamVR overlay it is shown on, the laser pointer, and the values in VR/config.txt.
#include "vr.h"
#include <Windows.h>
#include "sdk.h"
#include "game.h"
#include "menu/settings_panel.h"
#include "menu/config_patch.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <system_error>
#include <vector>
#include <sstream>
#include <unordered_map>

namespace
{
const char *kConfigPath = "VR\\config.txt";

// The open panel: centered in front of you, closer than the menu (which sits at 3 m) so it covers it like a sub menu.
const float kPanelWidthMeters = 1.5f;
const float kPanelDistance = 2.0f;
const float kPanelSideAngleDeg = 0.f;
const float kPanelDrop = 0.10f;         // below eye level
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

// The folder the launcher keeps its own logs in (%APPDATA%\\Portal2VRComplete, or P2VR_DATA_DIR if that is set), so
// the panel's log sits next to launcher.log and is not left behind in the game folder when the mod is removed.
// Empty if it cannot be made; the log is then simply not written.
const std::filesystem::path &dataDir()
{
    static const std::filesystem::path dir = [] {
        std::filesystem::path d;
        char *value = nullptr;
        size_t n = 0;
        if (_dupenv_s(&value, &n, "P2VR_DATA_DIR") == 0 && value && *value) d = value;
        free(value);
        if (d.empty())
        {
            value = nullptr;
            if (_dupenv_s(&value, &n, "APPDATA") == 0 && value && *value)
            {
                const std::filesystem::path root(value);
                d = root / "Portal2VRComplete";
                // Keep using the folder from before the rename if it is the only one there
                std::error_code old;
                if (!std::filesystem::exists(d, old) && std::filesystem::is_directory(root / "Portal2VRLauncher", old))
                    d = root / "Portal2VRLauncher";
            }
            free(value);
        }
        if (!d.empty())
        {
            std::error_code ec;
            std::filesystem::create_directories(d, ec);
            if (ec) d.clear();
        }
        return d;
    }();
    return dir;
}

// settings_panel.log in that folder: the console is not visible in VR, and when the panel stops updating, what
// SteamVR answered right before is the thing to look at. A new game run starts with a marker line, and the file
// starts over once it is bigger than 512 KB.
void panelLog(const std::string &line)
{
    static const double start = nowSeconds();
    static std::ofstream f = [] {
        std::ofstream out;
        if (dataDir().empty()) return out;
        const std::filesystem::path path = dataDir() / "settings_panel.log";
        std::error_code ec;
        const auto size = std::filesystem::exists(path, ec) ? std::filesystem::file_size(path, ec) : 0;
        out.open(path, size > 512 * 1024 ? std::ios::trunc : std::ios::app);
        if (out) out << "---- game started ----\n";
        return out;
    }();
    if (!f) return;
    char t[32];
    snprintf(t, sizeof(t), "[%8.1f] ", nowSeconds() - start);
    f << t << line << "\n";
    f.flush();
}

// --- how the pictures reach SteamVR ------------------------------------------------------------------------------------
// Every picture goes in with SetOverlayRaw. SteamVR answers each one with a VREvent_ImageLoaded (or ImageFailed) event
// for that overlay, and if those events are never read it starts refusing every picture (RequestFailed, error 23)
// after about 200 of them per game run. So the events are read and thrown away (drainImageEvents below).
vr::EVROverlayError sendPicture(vr::IVROverlay *overlay, vr::VROverlayHandle_t h, const menu::Canvas &c)
{
    return overlay->SetOverlayRaw(h, (void *)c.data(), c.width(), c.height(), 4);
}

// Reads and drops the events of an overlay, ImageLoaded / ImageFailed above all. Returns how many there were.
int g_imageEvents = 0, g_imageFailed = 0;

// How long the panel's own work took (drawing the pictures that changed and comparing them with the ones SteamVR
// already has), as opposed to the SteamVR call that is timed per upload. The slowest one is in the log.
double g_maxUpdateMs = 0;
std::string msText(double ms)
{
    char t[16];
    snprintf(t, sizeof(t), "%.1f", ms);
    return t;
}
void drainImageEvents(vr::IVROverlay *overlay, vr::VROverlayHandle_t h)
{
    if (h == vr::k_ulOverlayHandleInvalid) return;
    vr::VREvent_t ev;
    while (overlay->PollNextOverlayEvent(h, &ev, sizeof(ev)))
    {
        if (ev.eventType == vr::VREvent_ImageLoaded) ++g_imageEvents;
        else if (ev.eventType == vr::VREvent_ImageFailed)
        {
            if (++g_imageFailed <= 10) panelLog("SteamVR could not load a picture (ImageFailed event)");
        }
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
        b("SteadyGun", vr->m_SteadyGun);
        b("GunCollision", vr->m_GunCollision);
        f("CrosshairSize", vr->m_CrosshairSize);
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
        auto it = m_Bindings.find(key);
        return it == m_Bindings.end() ? 0.0 : it->second.get();
    }

    void set(const std::string &key, double value) override
    {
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
        if (name == "recenter") m_VR->ResetPosition();
        else if (name == "close") m_VR->m_SettingsOpen = false;
    }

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
    VR *m_VR;
    std::unordered_map<std::string, Binding> m_Bindings;
    std::unordered_map<std::string, double> m_Shown;
    std::vector<std::pair<std::string, std::string>> m_Pending;
    double m_PendingSince = 0, m_LastChange = 0;
};

namespace
{
vr::HmdMatrix34_t placeInFront(const vr::HmdMatrix34_t &hmd, float sideDeg, float distance, float drop)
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

    return vr::HmdMatrix34_t{ nz, 0.f, nx, px,
                              0.f, 1.f, 0.f, py,
                              -nx, 0.f, nz, pz };
}
} // namespace

// Puts one layer of the panel where it belongs on the panel plane. The layers are cut out of the panel, so the
// position is the panel's centre moved by the layer's offset, and the width is the layer's share of the panel's width.
// `tier` lifts layers that are drawn on top of others a hair towards the viewer as well as raising their sort order.
static void placeLayer(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, vr::ETrackingUniverseOrigin space,
                       const vr::HmdMatrix34_t &panel, const menu::SettingsPanel::Layer &l, int tier)
{
    const float mPerPx = kPanelWidthMeters / (float)menu::SettingsPanel::kWidth;
    const float dx = (l.x + l.w / 2 - menu::SettingsPanel::kWidth / 2.f) * mPerPx;
    const float dy = (menu::SettingsPanel::kHeight / 2.f - (l.y + l.h / 2)) * mPerPx;
    const float dz = tier * 0.002f;

    vr::HmdMatrix34_t m = panel;
    // columns of the panel matrix: right = (m00, m10, m20), up = (m01, m11, m21), towards the viewer = (m02, m12, m22)
    for (int r = 0; r < 3; ++r)
        m.m[r][3] = panel.m[r][3] + panel.m[r][0] * dx + panel.m[r][1] * dy + panel.m[r][2] * dz;

    overlay->SetOverlayWidthInMeters(handle, l.w * mPerPx);
    overlay->SetOverlayTransformAbsolute(handle, space, &m);
}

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

// Creates the SteamVR overlay(s) of one panel layer, hidden and without a picture. Called once per layer, at start.
void VR::CreateSettingsLayer(int l)
{
    const vr::HmdVector2_t panelScale = { (float)menu::SettingsPanel::kWidth, (float)menu::SettingsPanel::kHeight };
    // layers that get re-sent while they are on screen (rows, tabs, background) have two overlays that are swapped
    const int copies = m_SettingsPanel->layer(l).buffered ? 2 : 1;
    for (int b = 0; b < 2; ++b)
    {
        m_SettingsHandles[l][b] = vr::k_ulOverlayHandleInvalid;
        if (b >= copies) continue;
        const std::string key = "P2VRSettings" + std::to_string(l) + (b ? "B" : "A");
        const vr::EVROverlayError cerr = m_Overlay->CreateOverlay(key.c_str(), "Portal 2 VR Complete Settings", &m_SettingsHandles[l][b]);
        if (cerr != vr::VROverlayError_None)
            panelLog("CreateOverlay " + key + " failed (error " + std::to_string((int)cerr) + ")");
        m_Overlay->SetOverlayWidthInMeters(m_SettingsHandles[l][b], kPanelWidthMeters);
        m_Overlay->SetOverlaySortOrder(m_SettingsHandles[l][b], 20 + layerTier(l));        // above the menu overlay

        // Only the background takes the laser. The layers on top are just pictures, so the pointer keeps
        // landing on the background and every pointer position is in panel pixels.
        if (l == menu::SettingsPanel::kLayerBase)
        {
            m_Overlay->SetOverlayInputMethod(m_SettingsHandles[l][b], vr::VROverlayInputMethod_Mouse);
            m_Overlay->SetOverlayFlag(m_SettingsHandles[l][b], vr::VROverlayFlags_SendVRDiscreteScrollEvents, true);
            m_Overlay->SetOverlayMouseScale(m_SettingsHandles[l][b], &panelScale);
        }
        else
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
    panelLog("panel opened (uploads since last time: " + std::to_string(m_SettingsUploads) + ", total " + std::to_string(m_SettingsUploadsTotal) + ")");
    m_SettingsUploads = 0;
    // A hidden overlay keeps its picture, so reopening sends only what changed. Only the very first open sends everything.
    static bool firstOpen = true;
    for (int l = 0; l < kSettingsLayerCount; ++l)
        HideSettingsLayer(l, firstOpen);
    m_SettingsPanel->invalidate();
    m_SettingsPanel->update();
    if (firstOpen) m_SettingsPanel->resendAll();       // the overlays hold no pictures yet
    firstOpen = false;
}

void VR::HideSettingsLayers()
{
    for (int l = 0; l < kSettingsLayerCount; ++l)
        HideSettingsLayer(l, false);
    m_SettingsVisible = m_SettingsHovered = false;
}

// Where the panel (and the tab) is placed: in front of the head, taken when the menu is opened.
void VR::RepositionSettingsPanel()
{
    const vr::HmdMatrix34_t &hmd = m_Poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking;
    const auto space = vr::VRCompositor()->GetTrackingSpace();

    m_SettingsSpace = space;
    m_SettingsPose = placeInFront(hmd, kPanelSideAngleDeg, kPanelDistance, kPanelDrop);

    // Every layer sits at the panel's pose plus its own offset, and an overlay keeps the position it was last given.
    // Reopening the panel only re-sends the pictures that changed (see PrepareSettingsLayers), so the other layers
    // have to be moved along here. Otherwise they stay where the panel was the last time while the re-sent ones
    // appear at the new place, and pieces of the panel end up misaligned on top of each other.
    for (int l = 0; l < kSettingsLayerCount; ++l)
    {
        const menu::SettingsPanel::Layer &layer = m_SettingsPanel->layer(l);
        if (layer.w <= 0) continue;                      // never drawn yet: it is placed when its picture is sent
        for (int b = 0; b < 2; ++b)
            if (m_SettingsHandles[l][b] != vr::k_ulOverlayHandleInvalid)
                placeLayer(m_Overlay, m_SettingsHandles[l][b], space, m_SettingsPose, layer, layerTier(l));
    }

    vr::HmdMatrix34_t tab = placeInFront(hmd, kTabSideAngleDeg, kTabDistance, kTabDrop);
    for (int i = 0; i < 2; ++i)
        m_Overlay->SetOverlayTransformAbsolute(m_TabHandles[i], space, &tab);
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
    constexpr size_t kUploadBytesPerFrame = 2000000;
    size_t sent = 0;

    for (int l = 0; l < kSettingsLayerCount; ++l)
    {
        menu::SettingsPanel::Layer &layer = m_SettingsPanel->layer(l);
        if (!layer.pixels) continue;

        // a picture that is already up is replaced at most ~7 times a second, whatever the panel asks for
        if ((m_SettingsUploaded[l] || m_SettingsFails[l] > 0) && nowSeconds() - m_SettingsLastUpload[l] < 0.2) continue;

        const size_t bytes = layer.canvas.byteSize();
        if (sent > 0 && sent + bytes > kUploadBytesPerFrame) continue;      // next frame

        const int copies = layer.buffered ? 2 : 1;
        const int back = copies == 2 && m_SettingsUploaded[l] ? 1 - m_SettingsFront[l] : m_SettingsFront[l];
        const vr::VROverlayHandle_t h = m_SettingsHandles[l][back];
        placeLayer(m_Overlay, h, m_SettingsSpace, m_SettingsPose, layer, layerTier(l));
        const double t0 = nowSeconds();
        const vr::EVROverlayError err = sendPicture(m_Overlay, h, layer.canvas);
        g_drainUntil[l][back] = nowSeconds() + 1.5;
        const double ms = (nowSeconds() - t0) * 1000.0;
        if (ms > m_SettingsMaxUploadMs) m_SettingsMaxUploadMs = ms;
        if (ms > 15.0)
            panelLog("slow upload: layer " + std::to_string(l) + " took " + std::to_string((int)ms) + " ms");
        if (err != vr::VROverlayError_None)
        {
            ++m_SettingsFails[l];
            m_SettingsLastUpload[l] = nowSeconds();          // try again in 0.2 s, not every frame
            static int refused = 0;
            if (++refused <= 20 || refused % 200 == 0)
                panelLog("SteamVR refused layer " + std::to_string(l) + " (error " + std::to_string((int)err) + "), refusals so far " + std::to_string(refused));
            continue;
        }
        m_SettingsFails[l] = 0;
        m_SettingsLastUpload[l] = nowSeconds();
        sent += bytes;
        ++m_SettingsUploads;
        if (++m_SettingsUploadsTotal % 100 == 0)
            panelLog("uploads so far: " + std::to_string(m_SettingsUploadsTotal) + ", slowest " + std::to_string((int)m_SettingsMaxUploadMs) + " ms, image events read " + std::to_string(g_imageEvents) + ", slowest panel update " + msText(g_maxUpdateMs) + " ms");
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

// Called every frame. `menuOpen` = the pause menu or main menu is up.
void VR::UpdateSettingsPanel(bool menuOpen)
{
    if (!m_SettingsPanel) return;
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
                if (now < g_drainUntil[l][b] && !(l == menu::SettingsPanel::kLayerBase && m_SettingsHovered))
                    drainImageEvents(m_Overlay, m_SettingsHandles[l][b]);
        for (int i = 0; i < 2; ++i)
            if (now < g_drainUntil[menu::SettingsPanel::kLayerCount + i][0] && !m_TabHot)
                drainImageEvents(m_Overlay, m_TabHandles[i]);
    }

    if (m_SettingsReload.exchange(false))
        m_SettingsPanel->invalidate();

    host->flush(!menuOpen);     // when the menu closes make sure nothing is left unsaved

    if (!menuOpen)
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
    }

    m_SettingsPanel->tick(nowSeconds());
    const double updateStart = nowSeconds();
    m_SettingsPanel->update();
    const double updateMs = (nowSeconds() - updateStart) * 1000.0;
    if (updateMs > g_maxUpdateMs) g_maxUpdateMs = updateMs;
    static int slowUpdates = 0;
    if (updateMs > 5.0 && ++slowUpdates <= 20)
        panelLog("slow panel update: " + msText(updateMs) + " ms");
    UploadSettingsLayers();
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

        constexpr int kBase = menu::SettingsPanel::kLayerBase;
        const bool hover = pointingAt(m_SettingsHandles[kBase][m_SettingsFront[kBase]]);
        for (int b = 0; b < 2; ++b)
            m_Overlay->SetOverlayFlag(m_SettingsHandles[kBase][b], vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, hover);
        m_Overlay->SetOverlayFlag(m_MainMenuHandle, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, false);

        if (!hover)
        {
            if (m_SettingsHovered) { m_SettingsPanel->pointerLeave(); m_SettingsHovered = false; }
            return true;
        }
        m_SettingsHovered = true;

        vr::VREvent_t ev;
        for (int b = 0; b < 2; ++b)
        {
            while (m_Overlay->PollNextOverlayEvent(m_SettingsHandles[kBase][b], &ev, sizeof(ev)))
            {
                switch (ev.eventType)
                {
                case vr::VREvent_MouseMove:
                    // overlay mouse coordinates start at the bottom left, the panel works from the top left
                    m_SettingsPanel->pointerMove(ev.data.mouse.x, menu::SettingsPanel::kHeight - ev.data.mouse.y);
                    break;
                case vr::VREvent_MouseButtonDown: m_SettingsPanel->pointerDown(); break;
                case vr::VREvent_MouseButtonUp: m_SettingsPanel->pointerUp(); break;
                case vr::VREvent_ScrollDiscrete: m_SettingsPanel->scroll((int)ev.data.scroll.ydelta); break;
                }
            }
        }
        return true;
    }

    if (!m_TabVisible) return false;

    const bool hot = pointingAt(m_TabHandles[m_TabHot ? 1 : 0]);
    if (hot != m_TabHot)
    {
        // show the other picture first, then hide this one: no flicker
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
                m_SettingsOpen = true;
        }
    }
    return true;
}
