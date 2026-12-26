#include "settings_panel.h"
#include "font_data.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include "chapter_art.h"
#include <map>
#include <memory>
#include <tuple>

namespace menu {

namespace {

// Portal 2's own two looks. The title list (main menu) is pale capitals on the dark scene with a grey bar;
// everything else is one of the game's dialogs: a light plate with a soft shade round its edges, a faint grid, black
// text and a charcoal bar.
const Color kInk       = rgb(14, 15, 16);             // text on the light plate
const Color kInkDim    = rgb(72, 74, 77);
const Color kHeading   = rgb(122, 124, 127);          // like the game's MOVEMENT / KEY/BUTTON headings
const Color kBar       = rgb(58, 59, 61);             // the selected row of a dialog
const Color kFrontBar  = rgb(96, 98, 101);            // the selected row of a title list
const Color kFrontText = rgb(188, 191, 194);
const Color kWhite     = rgb(246, 247, 248);
const Color kWhiteDim  = rgb(200, 202, 204);
const Color kChanged   = rgb(12, 96, 150);
const Color kBlue      = rgb(30, 142, 176);           // the blue of the game's logo
const Color kBlueLight = rgb(120, 200, 236);

constexpr float kTitleH = 92.f;                    // the white title tab on top of the panel
constexpr float kPanelTop = 92.f, kPanelBottom = 692.f;
constexpr float kTabsY = 106.f, kTabH = 52.f;
constexpr float kRowsTop = 176.f, kRowH = 60.f, kRowStride = 64.f;
constexpr float kButtonsY = 708.f;
constexpr float kPad = 34.f;
constexpr float kInnerRight = SettingsPanel::kWidth - kPad - 14.f;
// The "are you sure" dialogs, measured from the game's: a title tab, a short body and two buttons under the plate.
constexpr float kAskTop = 110.f, kAskTabH = 157.f, kAskH = 471.f, kAskButtonsY = kAskTop + 510.f, kAskButtonH = 48.f;
constexpr int kQuitTabW = 471, kExitTabW = 785;

float measure(Font& f, const std::string& s, float px, float tracking)
{
    Canvas tmp(1, 1);
    return tmp.textWidth(f, s, px, tracking);
}

const Canvas& painted(int w, int h, int tabW, int tabH);        // further down

Font& fontMedium() { static Font f(kBarlowRegular, kBarlowRegularSize); return f; }
Font& fontBold()   { static Font f(kBarlowBold, kBarlowBoldSize); return f; }

std::string formatNumber(const Item& it, double v)
{
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.*f", it.decimals, v);
    std::string s = buf;
    if (!it.unit.empty()) s += it.unit;
    return s;
}

Item toggle(const char* key, const char* label, const char* hint, bool def)
{
    Item i; i.kind = Item::Toggle; i.key = key; i.label = label; i.hint = hint; i.def = def ? 1 : 0; return i;
}

Item number(const char* key, const char* label, const char* hint, double def, double mn, double mx, double step,
            int decimals, const char* unit = "")
{
    Item i; i.kind = Item::Number; i.key = key; i.label = label; i.hint = hint;
    i.def = def; i.min = mn; i.max = mx; i.step = step; i.decimals = decimals; i.unit = unit; return i;
}

Item choice(const char* key, const char* label, const char* hint, int def, std::vector<std::pair<int, std::string>> c)
{
    Item i; i.kind = Item::Choice; i.key = key; i.label = label; i.hint = hint; i.def = def; i.choices = std::move(c); return i;
}

// A pause menu row. An empty action makes it a line of text that cannot be clicked.
Item row(const std::string& action, const std::string& label, const std::string& hint, const std::string& detail = "",
         bool submenu = false)
{
    Item i; i.kind = Item::Link; i.key = action; i.label = label; i.hint = hint; i.unit = detail; i.submenu = submenu; return i;
}

} // namespace

SettingsPanel::SettingsPanel(SettingsHost* host) : host_(host)
{
    pages_ = {
        { "COMFORT", {
            toggle("SnapTurning", "Snap turning", "Turn in fixed steps instead of smoothly. Easier on the stomach.", true),
            number("SnapTurnAngle", "Snap turn angle", "How many degrees one snap turn rotates you.", 45, 15, 90, 5, 0, "\xB0"),
            number("TurnSpeed", "Smooth turn speed", "How fast the view rotates when snap turning is off.", 0.15, 0.02, 1.0, 0.01, 2),
            toggle("6DOF", "Positional tracking", "Follow your head position, not only where you look.", true),
            number("VignetteWalking", "Walking vignette", "Darkens the edges while you walk with the stick. 0 is off.", 0, 0, 1, 0.1, 1),
            number("VignetteAfterPortal", "Portal vignette", "Darkens the edges while a tilted view turns upright.", 1, 0, 1, 0.1, 1),
            number("MenuDistance", "Menu distance", "How far away the menu is. Applies the next time it opens.", 1.3, 0.8, 2.5, 0.1, 1, " m"),
        } },
        { "CONTROLS", {
            toggle("LeftHanded", "Left-handed", "Portal gun in the left hand.", false),
            choice("AimMode", "Aim indicator", "What shows where the portal gun is pointing.", 2,
                   { { 0, "None" }, { 1, "Dot" }, { 2, "Laser" } }),
            toggle("RoomScale", "Room-scale walking", "Walking in your room moves you in the game.", true),
            toggle("RoomScalePortals", "Walk through portals", "Peek, shoot and walk through portals in your room.", true),
            number("CrosshairSize", "Aim dot size", "Size of the dot when the aim indicator is set to Dot.", 1.0, 0.1, 5.0, 0.1, 1),
            number("HapticStrength", "Vibration", "How strongly the controllers buzz. 0 is off.", 1.0, 0, 1, 0.1, 1),
            toggle("PhysicalCrouch", "Physical crouch", "Duck in real life to duck in the game.", true),
        } },
        { "WEAPON", {
            number("ViewmodelPosCustomOffsetX", "Gun position X", "Nudge the portal gun in your hand.", 0, -10, 10, 0.1, 1),
            number("ViewmodelPosCustomOffsetY", "Gun position Y", "Nudge the portal gun in your hand.", 0, -10, 10, 0.1, 1),
            number("ViewmodelPosCustomOffsetZ", "Gun position Z", "Nudge the portal gun in your hand.", 0, -10, 10, 0.1, 1),
            number("ViewmodelAngCustomOffsetX", "Gun angle X", "Rotate the portal gun, in degrees.", 0, -180, 180, 1, 0, "\xB0"),
            number("ViewmodelAngCustomOffsetY", "Gun angle Y", "Rotate the portal gun, in degrees.", 0, -180, 180, 1, 0, "\xB0"),
            number("ViewmodelAngCustomOffsetZ", "Gun angle Z", "Rotate the portal gun, in degrees.", 0, -180, 180, 1, 0, "\xB0"),
            toggle("GunCollision", "Gun collision", "Walls stop the gun in your hand.", true),
            number("HeldObjectGap", "Held object distance", "How far from your hand carried objects sit.", 20, -12, 40, 2, 0),
        } },
        { "VISUALS", {
            number("VRScale", "World scale", "Bigger number = you feel smaller. Default 43.2.", 43.2, 20, 80, 0.5, 1),
            number("IPDScale", "IPD scale", "Distance between the eyes. 1.00 is your real IPD.", 1.0, 0.5, 1.5, 0.05, 2),
            choice("AntiAliasing", "Anti-aliasing", "Smoother edges, slower. Applies the next time the game starts.", 0,
                   { { 0, "Off" }, { 2, "2x" }, { 4, "4x" }, { 8, "8x" } }),
            toggle("RenderWindow", "Desktop mirror", "Renders the game a third time for the monitor. Costs performance.", false),
            toggle("ApplyPitchAndRollPortalRotationOffset", "Tilt through portals",
                   "The view tilts with the exit portal, then levels out. Can cause nausea.", false),
            toggle("FastSubmit", "Fast frames", "More frames per second. Turn off if the picture glitches.", true),
            toggle("PauseMenuVR", "VR menus", "Off shows Portal 2's own main and pause menus, from the next time on.", true),
        } },
        { "GAME", {
            choice("Captions", "Captions", "Text for speech, or for speech and sounds.", 0,
                   { { 0, "Off" }, { 1, "Subtitles" }, { 2, "Captions" } }),
            choice("GameFunneling", "Portal funneling", "Helps you fall into portals.", 1, { { 0, "Off" }, { 1, "On" } }),
            choice("GameHints", "Game hints", "The on-screen tips.", 1, { { 0, "Off" }, { 1, "On" } }),
            number("GameVolume", "Sound volume", "Overall volume.", 100, 0, 100, 10, 0, "%"),
            number("GameMusic", "Music volume", "Music only.", 100, 0, 100, 10, 0, "%"),
        } },
    };
    for (const Page& pg : pages_)
        if ((int)pg.items.size() > kMaxRows) std::abort();      // a page needs a layer per row

    if ((int)pages_.size() > kMaxTabs) std::abort();

    settings_ = pages_;

    layers_.resize(kLayerCount);
    layers_[kLayerBase].kind = Layer::Base;     layers_[kLayerBase].buffered = true;
    layers_[kLayerTabs].kind = Layer::Tabs;     layers_[kLayerTabs].buffered = true;
    for (int i = 0; i < kMaxRows; ++i)
    {
        layers_[kLayerRow0 + i].kind = Layer::Row;        layers_[kLayerRow0 + i].buffered = true;
        layers_[kLayerHotRow0 + i].kind = Layer::HotRow;
    }
    for (int i = 0; i < kMaxTabs; ++i) layers_[kLayerHotTab0 + i].kind = Layer::HotTab;
    for (int i = 0; i < 2; ++i) layers_[kLayerHotBtn0 + i].kind = Layer::HotBtn;
    for (int i = 0; i <= kMaxRows; ++i) { layers_[kLayerHint0 + i].kind = Layer::Hint; layers_[kLayerHint0 + i].plane = 1; }
    layers_[kLayerPrevious].kind = Layer::Previous;
    layers_[kLayerPrevious].plane = -1;
    layers_[kLayerPrevious].buffered = true;
    buildLayout();

    painted(kSideWidth, kSideHeight, 0, 0);
    for (int tab : { kQuitTabW, kExitTabW })
        painted(kWidth, (int)kAskH, tab, (int)kAskTabH);
    for (const char* name : { "VR SETTINGS", "PAUSED", "LOAD GAME", "NEW GAME" })
        painted(kWidth, (int)kPanelBottom, (int)std::ceil(std::max(440.f, measure(fontBold(), name, 70, 0) + 80)), (int)kTitleH);
}

void SettingsPanel::setPage(int index)
{
    index = std::max(0, std::min((int)pages_.size() - 1, index));
    if (index == page_) return;
    page_ = index;
    if (screen_ == Screen::Settings) settingsPage_ = index;
    hover_ = rowHover_ = pressed_ = -1;
    buildLayout();
    // everything except the big background: a page change must not re-send 3.4 MB
    invalidate();
}

// Values may have changed behind our back (config reloaded) or the panel was just opened. Everything is drawn again,
// but only pictures that really differ from what the host already has are marked for upload (see commit()).
void SettingsPanel::invalidate()
{
    tabsDirty_ = hotTabsDirty_ = hintsDirty_ = hotBtnsDirty_ = previousDirty_ = true;
    rowsDirty_ = hotRowsDirty_ = 0xFFFFFFFFu;
    for (int& d : hotRowDown_) d = -1;
    hotBtnDown_[0] = hotBtnDown_[1] = 0;
}

void SettingsPanel::resendAll()
{
    const int n = (int)pages_[page_].items.size();
    for (int i = 0; i < kLayerCount; ++i)
    {
        Layer& l = layers_[i];
        if (!l.hashed) continue;
        // layers of rows this page does not have hold an older page's picture; they are drawn again when needed
        const bool unused = (i >= kLayerRow0 && i < kLayerRow0 + kMaxRows && i - kLayerRow0 >= n) ||
                            (i >= kLayerHotRow0 && i < kLayerHotRow0 + kMaxRows && i - kLayerHotRow0 >= n) ||
                            (i >= kLayerHint0 && i < kLayerHint0 + kMaxRows && i - kLayerHint0 >= n);
        l.pixels = !unused;
    }
}

void SettingsPanel::openMainMenu()
{
    history_.clear();
    ++navigation_;
    direction_ = 1;
    root_ = Screen::Main;
    saved_ = false;
    settingsPage_ = 0;
    pointerX_ = pointerY_ = -1;
    saves_ = host_->saves();
    showScreen(Screen::Main);
    cue_ = Cue::Accept;
}

void SettingsPanel::openPauseMenu()
{
    history_.clear();
    ++navigation_;
    direction_ = 1;
    root_ = Screen::Home;
    saved_ = false;
    settingsPage_ = 0;
    pointerX_ = pointerY_ = -1;
    showScreen(Screen::Home);
    cue_ = Cue::Accept;
}

void SettingsPanel::openSettings()
{
    history_.clear();
    ++navigation_;
    direction_ = 1;
    root_ = Screen::Settings;
    pointerX_ = pointerY_ = -1;
    if (screen_ != Screen::Settings) showScreen(Screen::Settings);
    cue_ = Cue::None;
}

bool SettingsPanel::back()
{
    if (root_ == Screen::Settings || screen_ == root_) return false;
    cue_ = Cue::Back;
    if (!history_.empty()) history_.pop_back();
    ++navigation_;
    direction_ = -1;
    if ((screen_ == Screen::Load || screen_ == Screen::NewGame) && listPage_ > 0)
    {
        --listPage_;
        buildScreen();
        refresh();
    }
    else
        showScreen(root_);
    return true;
}

void SettingsPanel::push()
{
    history_.push_back({ screen_, listPage_ });
    ++navigation_;
    direction_ = 1;
}

void SettingsPanel::showScreen(Screen s)
{
    screen_ = s;
    listPage_ = 0;
    page_ = s == Screen::Settings ? settingsPage_ : 0;
    buildScreen();
    refresh();
}

void SettingsPanel::buildScreen()
{
    if (screen_ == Screen::Settings) { pages_ = settings_; return; }

    Page p;
    if (screen_ == Screen::Home)
    {
        p.items = {
            row("resume", "Return to game", "Back to the test chamber."),
            row("save", "Save game", "Make a new save right here.", saved_ ? "Saved" : ""),
            row("loadmenu", "Load game", "Continue from an earlier save.", "", true),
            row("recenter", "Recenter", "Face forward: brings you and this menu to where you are looking."),
            row("vrsettings", "VR settings", "Comfort, controls, weapon and visuals.", "", true),
            row("classic", "Portal 2 menu", "Portal 2's own pause screen: options, add-ons and the rest."),
            row("exitmenu", "Exit to main menu", "Leave this map.", "", true),
        };
    }
    else if (screen_ == Screen::Main)
    {
        if (!saves_.empty())
            p.items.push_back(row("continue", "Continue", "Load your latest save.", saves_[0].title));
        p.items.push_back(row("newgame", "New game", "Start the story at a chapter.", "", true));
        p.items.push_back(row("loadmenu", "Load game", "Continue from an earlier save.", "", true));
        p.items.push_back(row("vrsettings", "VR settings", "Comfort, controls, weapon and visuals.", "", true));
        p.items.push_back(row("classic", "Portal 2 menu", "Co-op, community test chambers, options and extras."));
        p.items.push_back(row("quitmenu", "Quit game", "Close Portal 2.", "", true));
    }
    else if (screen_ == Screen::NewGame)
    {
        const int count = std::min(chapterCount(), std::max(1, host_->unlockedChapters()));
        const int first = listPage_ * kChaptersPerScreen;
        for (int i = first; i < count && i < first + kChaptersPerScreen; ++i)
            p.items.push_back(row("map:" + chapterFirstMap(i), chapterName(i), "Start this chapter.",
                                  "Chapter " + std::to_string(i + 1)));
        // the game's chapter picture; failing that, the newest save made in the chapter
        for (int i = 0; i < (int)p.items.size(); ++i) if (p.items[i].key != "older") p.items[i].chapter = first + i;
        for (int i = 0; i < (int)p.items.size(); ++i)
            for (const SaveEntry& s : saves_)
                if (s.title == chapterName(first + i) && !s.picture.empty()) { p.items[i].picture = s.picture; break; }
        if (first + kChaptersPerScreen < count)
            p.items.push_back(row("older", "More chapters", "The chapters after these.", "", true));
    }
    else if (screen_ == Screen::Load)
    {
        const int first = listPage_ * kSavesPerScreen;
        for (int i = first; i < (int)saves_.size() && i < first + kSavesPerScreen; ++i)
        {
            p.items.push_back(row("load:" + saves_[i].name, saves_[i].title,
                                  root_ == Screen::Main ? "Load this save."
                                      : "Load this save. Progress since your last save is lost.", saves_[i].detail));
            p.items.back().picture = saves_[i].picture;
            for (int ch = 0; ch < chapterCount(); ++ch)
                if (chapterName(ch) == saves_[i].title) p.items.back().chapter = ch;
        }
        if (first + kSavesPerScreen < (int)saves_.size())
            p.items.push_back(row("older", "Older saves", "The saves made before these.", "", true));
        if (p.items.empty()) p.items.push_back(row("", "No saved games", ""));
    }
    // the two "are you sure" dialogs have no rows, only their two buttons (buildLayout)
    pages_ = { p };
}

void SettingsPanel::refresh()
{
    hover_ = rowHover_ = pressed_ = lastHover_ = -1;
    buildLayout();
    invalidate();
    baseDirty_ = true;          // the title and the buttons differ per screen; an unchanged picture is not sent again
    // the pointer has not moved, so what is under it now is pointed at right away
    if (pointerX_ >= 0) pointerMove(pointerX_, pointerY_);
}

void SettingsPanel::link(const std::string& action)
{
    if (action.empty()) return;
    cue_ = Cue::Accept;
    if (action == "loadmenu" || action == "vrsettings" || action == "exitmenu" || action == "older" ||
        action == "newgame" || action == "quitmenu")
        push();
    if (action == "loadmenu") { saves_ = host_->saves(); showScreen(Screen::Load); }
    else if (action == "vrsettings") showScreen(Screen::Settings);
    else if (action == "exitmenu") showScreen(Screen::ConfirmExit);
    else if (action == "older") { ++listPage_; buildScreen(); refresh(); }
    else if (action == "newgame") showScreen(Screen::NewGame);
    else if (action == "quitmenu") showScreen(Screen::ConfirmQuit);
    else if (action == "continue") { if (!saves_.empty()) host_->action("load:" + saves_[0].name); }
    else
    {
        host_->action(action);
        if (action == "save") { saved_ = true; buildScreen(); markRow(1); }
    }
}

const char* SettingsPanel::title() const
{
    switch (screen_)
    {
    case Screen::Home: return "PAUSED";
    case Screen::Main: return "PORTAL 2 VR COMPLETE";
    case Screen::Load: return "LOAD GAME";
    case Screen::NewGame: return "NEW GAME";
    case Screen::ConfirmQuit: return "Portal 2";
    case Screen::ConfirmExit: return "Exit To Main Menu?";
    default: return "VR SETTINGS";
    }
}

// What the pointer is on, as one number; -1 for nothing. A change to something is worth a sound.
int SettingsPanel::hoverId() const
{
    if (hotTab() >= 0) return 100 + hotTab();
    if (hotButton() >= 0) return 200 + hotButton();
    return hotRow();
}

void SettingsPanel::buildLayout()
{
    hits_.clear();

    // tabs
    const float gap = 10.f, left = kPad, right = kWidth - kPad;
    const float tabW = (right - left - gap * (pages_.size() - 1)) / pages_.size();
    for (size_t t = 0; screen_ == Screen::Settings && t < pages_.size(); ++t)
        hits_.push_back({ Hit::Tab, left + t * (tabW + gap), kTabsY, tabW, kTabH, (int)t, 0 });

    // rows
    const auto& items = pages_[page_].items;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const Item& it = items[i];
        const float top = kRowsTop + i * kRowStride;
        const float cy = top + kRowH / 2;
        switch (it.kind)
        {
        case Item::Toggle:
            hits_.push_back({ Hit::Toggle, kInnerRight - 300, top, 300, kRowH, (int)i, 0 });
            break;
        case Item::Number:
        case Item::Choice:
            hits_.push_back({ Hit::Plus,  kInnerRight - 60, top, 60, kRowH, (int)i, 0 });
            hits_.push_back({ Hit::Minus, kInnerRight - 60 - 180 - 60, top, 60, kRowH, (int)i, 0 });
            break;
        case Item::Button:
            hits_.push_back({ Hit::Button, kInnerRight - 230, cy - 24, 230, 48, (int)i, 0 });
            break;
        case Item::Link:
            if (!it.key.empty()) hits_.push_back({ Hit::Button, 0, top, (float)kWidth, kRowH, (int)i, 0 });
            break;
        }
    }

    if (asking())
    {
        const float w = screen_ == Screen::ConfirmQuit ? 148.f : 142.f;
        hits_.push_back({ Hit::Confirm, 0, kAskButtonsY, w, kAskButtonH, -1, 0 });
        hits_.push_back({ Hit::Close, w + 38, kAskButtonsY, 198, kAskButtonH, -1, 0 });
    }
    else if (screen_ != root_ || root_ == Screen::Settings) hits_.push_back({ Hit::Close, 0, kButtonsY, 170, 54, -1, 0 });
    if (screen_ == Screen::Settings) hits_.push_back({ Hit::ResetPage, 186, kButtonsY, 290, 54, -1, 0 });
}

int SettingsPanel::hitAt(float x, float y) const
{
    for (int i = (int)hits_.size() - 1; i >= 0; --i)
    {
        const Hit& h = hits_[i];
        if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return i;
    }
    return -1;
}

void SettingsPanel::pointerMove(float x, float y)
{
    // Hands are never quite still. Whatever is lit keeps the pointer until it is clearly outside it, so aiming at the
    // line between two things does not flip back and forth.
    constexpr float kHold = 14.f;
    const int lit = hotRow();
    if (hover_ >= 0 && (hits_[hover_].type == Hit::Tab || hits_[hover_].item < 0))
    {
        const Hit& h = hits_[hover_];
        if (x >= h.x - kHold && x < h.x + h.w + kHold && y >= h.y - kHold && y < h.y + h.h + kHold)
        {
            x = std::max(h.x, std::min(h.x + h.w - 1, x));
            y = std::max(h.y, std::min(h.y + h.h - 1, y));
        }
    }
    else if (lit >= 0)
    {
        const float top = kRowsTop + lit * kRowStride;
        if (y >= top - kHold && y < top + kRowH + kHold)
            y = std::max(top, std::min(top + kRowH - 1, y));
    }
    int h = hitAt(x, y);
    // A row counts as hovered when the pointer is anywhere on it, so its hint shows up.
    if (h < 0 && y >= kRowsTop && x >= 0 && x <= kWidth)
    {
        int row = (int)((y - kRowsTop) / kRowStride);
        if (row >= 0 && row < (int)pages_[page_].items.size() && (y - kRowsTop) - row * kRowStride <= kRowH + 2)
            rowHover_ = row;
        else
            rowHover_ = -1;
    }
    else
        rowHover_ = h >= 0 && hits_[h].item >= 0 && hits_[h].type != Hit::Tab ? hits_[h].item : -1;
    hover_ = h;
    pointerX_ = x;
    pointerY_ = y;
    const int id = hoverId();
    if (id != lastHover_ && id >= 0 && cue_ == Cue::None) cue_ = Cue::Focus;
    lastHover_ = id;
}

void SettingsPanel::pointerLeave()
{
    hover_ = rowHover_ = lastHover_ = -1;
    pressed_ = -1;
    pointerX_ = pointerY_ = -1;
}

void SettingsPanel::pointerDown()
{
    pressed_ = hover_;
    if (pressed_ < 0) return;
    pressedAt_ = lastRepeat_ = now_;
    Hit::Type t = hits_[pressed_].type;
    if (t == Hit::Minus || t == Hit::Plus) activate(pressed_, false);
}

void SettingsPanel::pointerUp()
{
    int p = pressed_;
    pressed_ = -1;
    if (p < 0 || p != hover_) return;
    Hit::Type t = hits_[p].type;
    if (t != Hit::Minus && t != Hit::Plus) activate(p, false);
}

void SettingsPanel::scroll(int ticks)
{
    if (ticks) setPage(page_ - (ticks > 0 ? 1 : -1));
}

bool SettingsPanel::tick(double nowSeconds)
{
    now_ = nowSeconds;
    if (pressed_ < 0 || pressed_ != hover_) return false;
    Hit::Type t = hits_[pressed_].type;
    if ((t == Hit::Minus || t == Hit::Plus) && now_ - pressedAt_ > 0.45 && now_ - lastRepeat_ > 0.06)
    {
        lastRepeat_ = now_;
        activate(pressed_, true);
        return true;
    }
    return false;
}

void SettingsPanel::stepNumber(const Item& it, int dir)
{
    if (it.kind == Item::Choice)
    {
        // arrows walk through the options and wrap around, like the game's own option rows
        int cur = 0, n = (int)it.choices.size();
        for (int i = 0; i < n; ++i)
            if (it.choices[i].first == (int)std::lround(host_->get(it.key))) cur = i;
        host_->set(it.key, it.choices[(cur + dir + n) % n].first);
        cue_ = Cue::Accept;
        return;
    }
    double v = host_->get(it.key) + dir * it.step;
    double p = std::pow(10.0, it.decimals + 1);
    v = std::round(v * p) / p;
    v = std::max(it.min, std::min(it.max, v));
    cue_ = std::fabs(v - host_->get(it.key)) > 1e-6 ? Cue::Accept : Cue::Invalid;
    host_->set(it.key, v);
}

void SettingsPanel::resetPage()
{
    for (const Item& it : pages_[page_].items)
        if (it.kind != Item::Button) host_->set(it.key, it.def);
    rowsDirty_ = hotRowsDirty_ = 0xFFFFFFFFu;
}

void SettingsPanel::activate(int hit, bool repeat)
{
    const Hit h = hits_[hit];       // a copy: a click can change the screen, and with it hits_
    const Cue before = cue_;
    switch (h.type)
    {
    case Hit::Tab: setPage(h.item); cue_ = Cue::Accept; break;
    case Hit::ResetPage: resetPage(); cue_ = Cue::Accept; break;
    case Hit::Confirm: cue_ = Cue::Accept; host_->action(screen_ == Screen::ConfirmQuit ? "quit" : "exit"); break;
    case Hit::Close: cue_ = Cue::Back; if (!back()) host_->action("close"); break;
    case Hit::Minus: stepNumber(pages_[page_].items[h.item], -1); markRow(h.item); break;
    case Hit::Plus: stepNumber(pages_[page_].items[h.item], +1); markRow(h.item); break;
    case Hit::Toggle:
    {
        const Item& it = pages_[page_].items[h.item];
        host_->set(it.key, host_->get(it.key) > 0.5 ? 0.0 : 1.0);
        cue_ = Cue::Accept;
        markRow(h.item);
        break;
    }
    case Hit::ChoiceOpt:
    {
        const Item& it = pages_[page_].items[h.item];
        host_->set(it.key, it.choices[h.sub].first);
        markRow(h.item);
        break;
    }
    case Hit::Button:
    {
        const Item it = pages_[page_].items[h.item];
        if (it.kind == Item::Link) link(it.key);
        else { cue_ = Cue::Accept; host_->action(it.key); markRow(h.item); }
        break;
    }
    }
    if (repeat) cue_ = before;      // a held arrow ticks once, not sixteen times a second
}

// ------------------------------------------------------------------ drawing
namespace {

// solid triangle pointing left or right (the arrows next to an option value in the game's menus)
void arrow(Canvas& c, float cx, float cy, bool right, float s, Color col)
{
    for (float i = 0; i <= s; i += 1.f)
    {
        float x = right ? cx - s / 2 + i : cx + s / 2 - i;
        float h = (1.f - i / s) * s * 0.95f + 0.6f;
        c.line(x, cy - h, x, cy + h, 1.6f, col);
    }
}

// The plate every dialog of the game sits on: one L-shaped piece (the title tab and the body below it, or just a
// rectangle when tabW is 0), light in the middle, shading softly into grey at its edges, with a faint grid.
void gamePlate(Canvas& c, float w, float h, float tabW, float tabH)
{
    struct Edge { float x0, y0, x1, y1, shade; };
    const float top = tabW > 0 ? tabH : 0.f;
    std::vector<Edge> edges = { { w, top, w, h, .4f }, { 0, h, w, h, .4f }, { 0, 0, 0, h, .4f } };
    if (tabW > 0)       // the two edges at the inner corner are shaded less, or they pool into a dark spot there
    {
        edges.push_back({ 0, 0, tabW, 0, .4f });
        edges.push_back({ tabW, 0, tabW, tabH, .18f });
        edges.push_back({ tabW, tabH, w, tabH, .18f });
    }
    else edges.push_back({ 0, 0, w, 0, .4f });

    for (int py = 0; py < (int)h; ++py)
        for (int px = 0; px < (int)w; ++px)
        {
            const float x = px + 0.5f, y = py + 0.5f;
            if (tabW > 0 && y < tabH && x > tabW) continue;
            float d = 1e9f, light = 1.f;                // distance to the outline, and what its edges leave of the light
            for (const Edge& e : edges)
            {
                const float dx = std::max(0.f, std::max(e.x0 - x, x - e.x1));
                const float dy = std::max(0.f, std::max(e.y0 - y, y - e.y1));
                const float away = std::sqrt(dx * dx + dy * dy);
                d = std::min(d, away);
                const float s = std::max(0.f, 1.f - away / 130.f);
                light *= 1.f - e.shade * s * s;            // multiplied, so that corners come out round
            }
            int v = (int)std::lround(219.f * light + 8.f * (1.f - light));
            v = std::max(v, 132);
            const bool grid = px % 138 == 137 || py % 138 == 137 || px % 138 == 0 || py % 138 == 0;
            if (grid) v -= 11;
            if (d < 2.f) v = 118;                       // the thin rim
            c.set(px, py, rgb(v, v + 1, v + 2, 252));
        }
}

// Painting a plate works out every pixel: hundreds of milliseconds for a screen full of them, and the game (its
// sound too) stands still meanwhile. So each size is painted once and copied after that.
const Canvas& painted(int w, int h, int tabW, int tabH)
{
    static std::map<std::tuple<int, int, int, int>, std::unique_ptr<Canvas>> cache;
    std::unique_ptr<Canvas>& c = cache[std::make_tuple(w, h, tabW, tabH)];
    if (!c)
    {
        c.reset(new Canvas(w, h));
        c->clear(rgb(0, 0, 0, 0));
        gamePlate(*c, (float)w, (float)h, (float)tabW, (float)tabH);
    }
    return *c;
}

// Pale title-list text lies straight on the scene, as in the game, so it gets a soft dark shadow to stay readable.
void sceneText(Canvas& c, Font& font, const std::string& s, float x, float y, float px, Color color, Align align,
               float tracking = 0.f)
{
    const Color shade = rgb(0, 0, 0, 90);
    for (const float d : { 1.5f, 3.f })
        c.text(font, s, x + d, y + d, px, shade, align, tracking);
    c.text(font, s, x - 1.f, y, px, shade, align, tracking);
    c.text(font, s, x, y, px, color, align, tracking);
}

void gameButton(Canvas& c, const SettingsPanel::Hit& h, const std::string& label, bool hot, bool down, Font& bold)
{
    c.fillRoundRect(h.x, h.y, h.w, h.h, 0, down ? rgb(120, 122, 124) : (hot ? rgb(222, 223, 225) : rgb(160, 162, 164)));
    c.shadeEdges(h.x, h.y, h.w, h.h, 20, 80);
    c.strokeRoundRect(h.x, h.y, h.w, h.h, 0, 2, rgb(70, 72, 74));
    c.text(bold, label, h.x + h.w / 2, h.y + h.h / 2 - 1, 36, kInk, Align::Center);
}

} // namespace

void SettingsPanel::drawHintIcon(Canvas& c, const std::string& label)
{
    const Color body = rgb(28, 30, 34, 235), line = rgb(255, 255, 255);
    const float mid = kHintIcon / 2.f;
    Font& bold = fontBold();
    const bool left = label.rfind("Left ", 0) == 0, right = label.rfind("Right ", 0) == 0;
    const std::string side = left ? "L" : right ? "R" : "";
    const auto has = [&](const char* part) { return label.find(part) != std::string::npos; };
    const auto outlined = [&](float x, float y, float w, float h, float radius) {
        c.fillRoundRect(x, y, w, h, radius, body);
        c.strokeRoundRect(x, y, w, h, radius, 6, line);
    };
    c.clear(rgb(0, 0, 0, 0));
    if (has("Trigger"))
    {
        outlined(18, 6, 92, 116, 40);
        c.text(bold, side + "T", mid, mid, 60, line, Align::Center);
    }
    else if (has("Grip"))
    {
        outlined(26, 4, 76, 120, 22);
        c.text(bold, side, mid, 48, 58, line, Align::Center);
        c.text(bold, "GRIP", mid, 92, 30, line, Align::Center);
    }
    else if (has("stick") || has("Stick") || has("Trackpad"))
    {
        c.fillCircle(mid, mid, 60, body);
        c.strokeCircle(mid, mid, 57, 6, line);
        c.fillCircle(mid, mid, 34, line);
        c.text(bold, side, mid, mid, 50, body, Align::Center);
    }
    else if (label.size() <= 2)
    {
        c.fillCircle(mid, mid, 60, body);
        c.strokeCircle(mid, mid, 57, 6, line);
        c.text(bold, label, mid, mid, 76, line, Align::Center);
    }
    else
    {
        // something unexpected: its name, shrunk to fit
        float px = 40;
        while (px > 14 && c.textWidth(bold, label, px) > kHintIcon - 14) px -= 2;
        outlined(3, 34, kHintIcon - 6, 60, 16);
        c.text(bold, label, mid, mid, px, line, Align::Center);
    }
}

void SettingsPanel::drawTab(Canvas& c, bool hot, const char* label)
{
    Font& bold = fontBold();
    c.clear(rgb(0, 0, 0, 0));
    if (hot) c.fillRoundRect(0, 0, kTabWidth, kTabHeight, 0, kBar);
    else c.paste(painted(kTabWidth, kTabHeight, 0, 0));
    c.text(bold, label, 34, kTabHeight / 2 - 1, 52, hot ? kWhite : kInk, Align::Left);
    arrow(c, kTabWidth - 44, kTabHeight / 2.f, true, 15, hot ? kWhite : kInk);
}

int SettingsPanel::hotRow() const
{
    const int n = (int)pages_[page_].items.size();
    int row = -1;
    if (hover_ >= 0 && hits_[hover_].type != Hit::Tab && hits_[hover_].item >= 0) row = hits_[hover_].item;
    else if (!(hover_ >= 0 && hits_[hover_].type == Hit::Tab)) row = rowHover_;
    if (row < 0 || row >= n) return -1;
    const Item& it = pages_[page_].items[row];
    return it.kind == Item::Link && it.key.empty() ? -1 : row;      // a line of text does not light up
}

int SettingsPanel::hotTab() const
{
    if (hover_ >= 0 && hits_[hover_].type == Hit::Tab) return hits_[hover_].item;
    return -1;
}

int SettingsPanel::hotButton() const
{
    if (hover_ < 0) return -1;
    if (hits_[hover_].type == Hit::Close) return 0;
    if (hits_[hover_].type == Hit::ResetPage || hits_[hover_].type == Hit::Confirm) return 1;
    return -1;
}

// The hit that is being held down on this row (+/- arrow or in-row button), or -1.
int SettingsPanel::downHitFor(int row) const
{
    if (row < 0 || row != hotRow() || pressed_ < 0 || pressed_ != hover_) return -1;
    const Hit& h = hits_[pressed_];
    if (h.item != row) return -1;
    return (h.type == Hit::Minus || h.type == Hit::Plus || h.type == Hit::Button) ? pressed_ : -1;
}

void SettingsPanel::setRect(Layer& l, float x, float y, float w, float h)
{
    const int pw = std::max(1, (int)std::ceil(w)), ph = std::max(1, (int)std::ceil(h));
    if (l.canvas.width() != pw || l.canvas.height() != ph) l.canvas.resize(pw, ph);
    l.x = x; l.y = y; l.w = (float)pw; l.h = (float)ph;
    l.canvas.clear(rgb(0, 0, 0, 0));
    l.canvas.setOrigin(x, y);
}

// A picture is only worth sending when it differs from the one the host has. Redrawing the same thing (a page that
// was opened again, USE DEFAULTS on defaults) therefore costs no upload at all.
void SettingsPanel::commit(Layer& l)
{
    uint64_t hsh = 1469598103934665603ull ^ ((uint64_t)l.canvas.width() << 32) ^ (uint64_t)l.canvas.height();
    const uint8_t* d = l.canvas.data();
    const size_t n = l.canvas.byteSize();
    size_t i = 0;
    for (; i + 8 <= n; i += 8)
    {
        uint64_t v;
        std::memcpy(&v, d + i, 8);
        hsh = (hsh ^ v) * 1099511628211ull;
        hsh ^= hsh >> 29;
    }
    for (; i < n; ++i) hsh = (hsh ^ d[i]) * 1099511628211ull;
    if (!l.hashed || hsh != l.hash)
    {
        l.hash = hsh;
        l.hashed = true;
        l.pixels = true;
        changed_ = true;
    }
}

void SettingsPanel::show(Layer& l, bool v)
{
    if (l.visible == v) return;
    l.visible = v;
    changed_ = true;
}

void SettingsPanel::drawBase()
{
    Layer& l = layers_[kLayerBase];
    setRect(l, 0, 0, kWidth, kHeight);
    paintBase(l.canvas);
    commit(l);
}

void SettingsPanel::paintBase(Canvas& c)
{
    Font& bold = fontBold();
    if (front())
    {
        c.clear(rgb(0, 0, 0, 0));           // no backing: the scene behind is the background
        const float px = 96.f;
        sceneText(c, bold, title(), kPad + 4, 92, px, rgb(232, 234, 236), Align::Left, 1.f);
        c.fillRoundRect(kPad + 4, 144, c.textWidth(bold, title(), px, 1.f), 5, 0, kBlue);
    }
    else if (asking())
    {
        const bool quit = screen_ == Screen::ConfirmQuit;
        c.blit(painted(kWidth, (int)kAskH, quit ? kQuitTabW : kExitTabW, (int)kAskTabH), 0, (int)kAskTop);
        c.text(bold, title(), 32, kAskTop + kAskTabH / 2, 86, kInk, Align::Left);
        const float cy = kAskTop + 315.f;
        c.fillCircle(79, cy, 45, rgb(150, 198, 220));       // the game's "i"
        c.fillCircle(79, cy - 22, 9, kInk);
        c.fillRoundRect(72, cy - 8, 14, 38, 0, kInk);
        c.text(fontMedium(), quit ? "Are you sure you want to quit?" : "Any unsaved progress will be lost.", 174, cy, 49,
               kHeading, Align::Left);
    }
    else
    {
        const float titleW = std::max(440.f, c.textWidth(bold, title(), 70, 0.f) + 80);
        c.paste(painted(kWidth, (int)kPanelBottom, (int)std::ceil(titleW), (int)kTitleH));
        c.text(bold, title(), 34, kTitleH / 2 + 6, 70, kInk, Align::Left);
    }

    for (const Hit& h : hits_)
    {
        if (h.type == Hit::ResetPage) gameButton(c, h, "Use Defaults", false, false, bold);
        if (h.type == Hit::Close) gameButton(c, h, asking() ? "CANCEL" : "Back", false, false, bold);
        if (h.type == Hit::Confirm) gameButton(c, h, confirmLabel(), false, false, bold);
    }
}

// One page name; `hot` = pointer on it. The open page is black and underlined, the others are grey headings.
static void drawTabLabel(Canvas& c, const SettingsPanel::Hit& h, const std::string& title, bool active, bool hot, Font& bold)
{
    c.text(bold, title, h.x + h.w / 2, h.y + h.h / 2 - 3, 38, active || hot ? kInk : kHeading, Align::Center);
    c.fillRoundRect(h.x - 5, h.y + h.h - (active ? 6 : 2), h.w + 10, active ? 6 : 2, 0, active ? kInk : rgb(120, 122, 124));
}

void SettingsPanel::drawTabs()
{
    Layer& l = layers_[kLayerTabs];
    setRect(l, 0, kTabsY, kWidth, kTabH);
    for (const Hit& h : hits_)
        if (h.type == Hit::Tab) drawTabLabel(l.canvas, h, pages_[h.item].title, h.item == page_, false, fontBold());
    commit(l);
}

void SettingsPanel::drawHotTabLayer(int t)
{
    Layer& l = layers_[kLayerHotTab0 + t];
    const Hit* hit = nullptr;
    for (const Hit& h : hits_) if (h.type == Hit::Tab && h.item == t) hit = &h;
    if (!hit) return;
    setRect(l, hit->x, hit->y, hit->w, hit->h);
    drawTabLabel(l.canvas, *hit, pages_[t].title, t == page_, true, fontBold());
    commit(l);
}

void SettingsPanel::drawHotBtnLayer(int which)
{
    Layer& l = layers_[kLayerHotBtn0 + which];
    const Hit::Type type = which == 0 ? Hit::Close : asking() ? Hit::Confirm : Hit::ResetPage;
    for (const Hit& h : hits_)
        if (h.type == type)
        {
            setRect(l, h.x, h.y, h.w, h.h);
            const char* label = which == 0 ? (asking() ? "CANCEL" : "Back") : asking() ? confirmLabel() : "Use Defaults";
            gameButton(l.canvas, h, label, true, hotBtnDown_[which] != 0, fontBold());
            commit(l);
        }
}

// The panel on the right. index 0..kMaxRows-1: about that row; kMaxRows: shown when nothing is pointed at.
// The pictures of the side panel. Every page change draws all of its help panels in one frame, so reading them from
// disk each time (the chapter pictures mean walking the whole of pak01) stalled the game. Each is read once.
namespace {

const Picture* chapterPicture(int chapter)
{
    static std::map<int, Picture> cache;                 // an empty picture: there is none
    auto found = cache.find(chapter);
    if (found == cache.end())
    {
        Picture p;
        if (!loadChapterArt("portal2", chapter, p)) p = Picture();
        found = cache.emplace(chapter, std::move(p)).first;
    }
    return found->second.width > 0 ? &found->second : nullptr;
}

// A save's screenshot is read again when the game has written it anew (quicksaves reuse their names).
const Picture* savePicture(const std::string& path)
{
    if (path.empty()) return nullptr;
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(path, ec);
    if (ec) return nullptr;
    static std::map<std::string, std::pair<std::filesystem::file_time_type, Picture>> cache;
    auto found = cache.find(path);
    if (found == cache.end() || found->second.first != written)
    {
        Picture p;
        if (!loadTga(path, p)) return nullptr;           // perhaps half written: try again next time
        found = cache.insert_or_assign(path, std::make_pair(written, std::move(p))).first;
    }
    return &found->second.second;
}

} // namespace

void SettingsPanel::drawHintLayer(int index)
{
    Layer& l = layers_[kLayerHint0 + index];
    setRect(l, 0, 0, kSideWidth, kSideHeight);
    Canvas& c = l.canvas;
    const auto& items = pages_[page_].items;
    const bool row = index < (int)items.size();
    c.paste(painted(kSideWidth, kSideHeight, 0, 0));

    // Load game and New game show the save's screenshot, like Portal 2 does (the first one until you point)
    const int shown = row ? index : 0;
    const Picture* art = nullptr;
    if ((screen_ == Screen::Load || screen_ == Screen::NewGame) && shown < (int)items.size())
    {
        const bool chapterFirst = screen_ == Screen::NewGame;
        art = chapterFirst ? chapterPicture(items[shown].chapter) : savePicture(items[shown].picture);
        if (!art) art = chapterFirst ? savePicture(items[shown].picture) : chapterPicture(items[shown].chapter);
    }
    const bool pictured = art != nullptr;
    if (pictured) c.picture(art->rgba.data(), art->width, art->height, 28, 24, kSideWidth - 56, 216);

    float y = pictured ? 288.f : 48.f;
    // word wrap
    auto paragraph = [&](const std::string& s, Font& f, float px, Color col, float step) {
        std::string line, word;
        for (size_t i = 0; i <= s.size(); ++i)
        {
            if (i < s.size() && s[i] != ' ') { word += s[i]; continue; }
            if (word.empty()) continue;
            const std::string wider = line.empty() ? word : line + " " + word;
            if (!line.empty() && c.textWidth(f, wider, px) > kSideWidth - 56)
            {
                c.text(f, line, 28, y, px, col);
                y += step;
                line = word;
            }
            else line = wider;
            word.clear();
        }
        if (!line.empty()) { c.text(f, line, 28, y, px, col); y += step; }
    };

    if (pictured)
    {
        paragraph(items[shown].label, fontBold(), 40, kInk, 40);
        paragraph(items[shown].unit, fontMedium(), 30, kInkDim, 32);
        commit(l);
        return;
    }
    paragraph(row ? items[index].label : std::string(title()), fontBold(), 44, kInk, 48);
    y += 16;
    paragraph(row ? items[index].hint
                  : "Point at an option and pull the trigger. The menu button or B goes back.",
              fontMedium(), 35, kInk, 40);
    if (row && (items[index].kind == Item::Number || items[index].kind == Item::Toggle))
    {
        const Item& it = items[index];
        y += 16;
        paragraph("Default: " + (it.kind == Item::Toggle ? std::string(it.def > 0.5 ? "Enabled" : "Disabled")
                                                         : formatNumber(it, it.def)),
                  fontMedium(), 32, kInkDim, 38);
    }
    commit(l);
}

// The screen you came from, drawn at half size (the host dims it).
void SettingsPanel::drawPreviousLayer()
{
    const Screen screen = screen_;
    const int listPage = listPage_, page = page_;
    const std::vector<Page> pages = pages_;
    const std::vector<Hit> hits = hits_;

    screen_ = history_.back().first;
    listPage_ = history_.back().second;
    page_ = 0;
    buildScreen();
    buildLayout();
    Canvas full(kWidth, kHeight);
    full.clear(rgb(0, 0, 0, 0));
    paintBase(full);
    for (int i = 0; i < (int)pages_[page_].items.size(); ++i) drawRow(full, i, false, -1);

    screen_ = screen; listPage_ = listPage; page_ = page; pages_ = pages; hits_ = hits;

    Layer& l = layers_[kLayerPrevious];
    setRect(l, 0, 0, kPrevWidth, kPrevHeight);
    const uint8_t* src = full.data();
    for (int y = 0; y < kPrevHeight; ++y)
        for (int x = 0; x < kPrevWidth; ++x)
        {
            int sum[4] = {};
            for (int k = 0; k < 4; ++k)
            {
                const uint8_t* p = src + ((size_t)(y * 2 + k / 2) * kWidth + x * 2 + (k & 1)) * 4;
                for (int ch = 0; ch < 4; ++ch) sum[ch] += p[ch];
            }
            if (sum[3])
                l.canvas.set(x, y, rgb(sum[0] / 4, sum[1] / 4, sum[2] / 4, sum[3] / 4));
        }
    commit(l);
}

// One option row: label on the left, value (and arrows / button) on the right.
// hot = the dark bar under the pointer. downHit = the arrow / button of this row that is being held down.
void SettingsPanel::drawRow(Canvas& c, int i, bool rowHot, int downHit)
{
    Font& reg = fontMedium();
    Font& bold = fontBold();
    const auto& items = pages_[page_].items;
    const Item& it = items[i];
    const float top = kRowsTop + i * kRowStride;

    const bool title_ = front();
    const float barX = title_ ? 18.f : 6.f, barW = kWidth - (title_ ? 36.f : 12.f);
    if (rowHot)
        c.fillRoundRect(barX, top, barW, kRowH, 0, title_ ? kFrontBar : kBar);
    // menu rows are the things you came for, so they are a size up; the title lists are in capitals like the game's
    std::string label = it.label;
    if (title_)
        for (char& ch : label) ch = (char)std::toupper((unsigned char)ch);
    const Color ink = rowHot ? kWhite : title_ ? kFrontText : kInk;
    const Color dim = rowHot ? kWhiteDim : title_ ? rgb(128, 133, 138) : kInkDim;
    const bool onScene = title_ && !rowHot;
    if (onScene) sceneText(c, reg, label, kPad + 4, top + kRowH / 2 - 1, 48.f, ink, Align::Left);
    else c.text(reg, label, kPad + 4, top + kRowH / 2 - 1, it.kind == Item::Link ? 48.f : 43.f, ink);

    // Like the game: the value sits on the right, right aligned, while the row is idle. Under the pointer it moves
    // into the middle of a cell with an arrow on each side (the cell the minus / plus hit areas cover).
    const float cy = top + kRowH / 2;
    const float cellCentre = kInnerRight - 150.f;
    const float leftArrowX = kInnerRight - 264.f, rightArrowX = kInnerRight - 36.f;

    if (it.kind == Item::Link)
    {
        const bool arrowed = it.submenu && !title_;      // the main menu's rows go without, as in the game
        const float right = arrowed ? kInnerRight - 40.f : kInnerRight;
        if (!it.unit.empty() && onScene)
            sceneText(c, reg, it.unit, right, cy - 1, 36, rgb(184, 188, 192), Align::Right);
        else if (!it.unit.empty())
            c.text(reg, it.unit, right, cy - 1, 36, dim, Align::Right);
        if (arrowed) arrow(c, kInnerRight - 10.f, cy, true, 12, ink);
    }
    else if (it.kind != Item::Button)
    {
        const double v = host_->get(it.key);
        std::string text;
        bool changed = false;
        if (it.kind == Item::Toggle)
            text = v > 0.5 ? "Enabled" : "Disabled";
        else if (it.kind == Item::Choice)
        {
            for (auto& ch : it.choices) { if (ch.first == (int)std::lround(v)) text = ch.second; }
        }
        else
        {
            text = formatNumber(it, v);
            changed = formatNumber(it, v) != formatNumber(it, it.def) && !rowHot;     // compare what is shown: 0.15f is not 0.15
        }

        if (rowHot)
        {
            const bool wrap = it.kind != Item::Number;          // toggles and choices wrap around, numbers stop at their limits
            const bool atMin = !wrap && v <= it.min + 1e-9, atMax = !wrap && v >= it.max - 1e-9;
            const bool leftDown = downHit >= 0 && hits_[downHit].type == Hit::Minus;
            const bool rightDown = downHit >= 0 && hits_[downHit].type == Hit::Plus;
            // a box around each arrow shows how big the thing to aim at is
            c.strokeRoundRect(leftArrowX - 26, top + 5, 52, kRowH - 10, 0, 2, rgb(255, 255, 255, 70));
            c.strokeRoundRect(rightArrowX - 26, top + 5, 52, kRowH - 10, 0, 2, rgb(255, 255, 255, 70));
            arrow(c, leftArrowX, cy, false, 12, atMin ? rgb(120, 122, 124) : (leftDown ? kBlueLight : kWhite));
            arrow(c, rightArrowX, cy, true, 12, atMax ? rgb(120, 122, 124) : (rightDown ? kBlueLight : kWhite));
            c.text(reg, text, cellCentre, cy - 1, 43, kWhite, Align::Center);
        }
        else
            c.text(reg, text, kInnerRight, cy - 1, 43, changed ? kChanged : ink, Align::Right);
    }
    else
    {
        // In the pointed-at row the button is always drawn lit: the row is only shown while the pointer is on it.
        for (size_t k = 0; k < hits_.size(); ++k)
        {
            const Hit& h = hits_[k];
            if (h.item == i && h.type == Hit::Button)
                gameButton(c, h, it.unit, rowHot, (int)k == downHit, bold);
        }
    }
}

void SettingsPanel::drawRowLayer(int i)
{
    Layer& l = layers_[kLayerRow0 + i];
    setRect(l, 0, kRowsTop + i * kRowStride, kWidth, kRowStride);
    drawRow(l.canvas, i, false, -1);
    commit(l);
}

// The dark bar is fully opaque so nothing of the idle row underneath shows through it.
void SettingsPanel::drawHotRowLayer(int i)
{
    Layer& l = layers_[kLayerHotRow0 + i];
    setRect(l, 0, kRowsTop + i * kRowStride, kWidth, kRowH);
    drawRow(l.canvas, i, true, hotRowDown_[i]);
    commit(l);
}

bool SettingsPanel::update()
{
    changed_ = false;
    const int n = (int)pages_[page_].items.size();

    // what is held down decides how the pointed-at layers look
    const int hr = hotRow();
    for (int i = 0; i < n; ++i)
    {
        const int want = downHitFor(i);
        if (want != hotRowDown_[i]) { hotRowDown_[i] = want; hotRowsDirty_ |= 1u << i; }
    }
    (void)hr;
    for (int k = 0; k < 2; ++k)
    {
        const int want = (hover_ >= 0 && pressed_ == hover_ && hotButton() == k) ? 1 : 0;
        if (want != hotBtnDown_[k]) { hotBtnDown_[k] = want; hotBtnsDirty_ = true; }
    }

    // pictures
    const bool tabbed = screen_ == Screen::Settings;
    if (baseDirty_) { drawBase(); baseDirty_ = false; }
    if (tabsDirty_ && tabbed) { drawTabs(); tabsDirty_ = false; }
    if (hotTabsDirty_ && tabbed)
    {
        for (int t = 0; t < (int)pages_.size(); ++t) drawHotTabLayer(t);
        hotTabsDirty_ = false;
    }
    if (hotBtnsDirty_) { drawHotBtnLayer(0); drawHotBtnLayer(1); hotBtnsDirty_ = false; }
    const bool help = screen_ != Screen::Main && screen_ != Screen::Home && !asking();     // those explain themselves
    if (hintsDirty_ && help)
    {
        hintsPending_ = ((1u << n) - 1u) | (1u << kMaxRows);
        hintsDirty_ = false;
    }
    if (!help) hintsPending_ = 0;
    if (previousDirty_ && !history_.empty()) { drawPreviousLayer(); previousDirty_ = false; }
    // Holding + or - changes a value many times a second. Two things keep that from flooding SteamVR with pictures:
    //  - the idle copy of the row under the pointer is covered by the pointed-at one anyway, so it is only redrawn
    //    (once) when the pointer leaves the row;
    //  - while an arrow repeats, the pointed-at row is redrawn a few times a second, and once more when it is let go.
    const bool repeating = pressed_ >= 0 && pressed_ == hover_ && now_ - pressedAt_ > 0.45;
    const int hot = hotRow();

    // Drawing every picture of a new page in one go held the game up long enough to hear it. What is on screen is
    // drawn at once; the pictures that only show when pointed at follow, a couple per frame.
    int spare = 2;
    const int shownHint = hot < 0 ? kMaxRows : hot;
    for (int i = 0; i <= kMaxRows; ++i)
    {
        const unsigned bit = 1u << i;
        if (!(hintsPending_ & bit)) continue;
        if (i != shownHint && spare-- <= 0) continue;
        drawHintLayer(i);
        hintsPending_ &= ~bit;
    }
    for (int i = 0; i < n; ++i)
    {
        const unsigned bit = 1u << i;
        if ((rowsDirty_ & bit) && i != hot) { drawRowLayer(i); rowsDirty_ &= ~bit; }
        if (hotRowsDirty_ & bit)
        {
            if (repeating && i == hot && now_ - lastHotDraw_[i] < 0.25) continue;
            if (i != hot && spare-- <= 0) continue;
            drawHotRowLayer(i);
            lastHotDraw_[i] = now_;
            hotRowsDirty_ &= ~bit;
        }
    }
    if (n < kMaxRows) { rowsDirty_ &= (1u << n) - 1u; hotRowsDirty_ &= (1u << n) - 1u; }

    // what is on screen: pointing at something only shows and hides pictures that are already there
    show(layers_[kLayerBase], true);
    show(layers_[kLayerPrevious], hasPrevious());
    show(layers_[kLayerTabs], tabbed);
    for (int i = 0; i < kMaxRows; ++i)
    {
        show(layers_[kLayerRow0 + i], i < n);
        show(layers_[kLayerHotRow0 + i], i < n && i == hotRow());
        show(layers_[kLayerHint0 + i], help && i < n && i == hotRow());
    }
    show(layers_[kLayerHint0 + kMaxRows], help && hotRow() < 0);
    for (int t = 0; t < kMaxTabs; ++t) show(layers_[kLayerHotTab0 + t], t == hotTab());
    for (int k = 0; k < 2; ++k) show(layers_[kLayerHotBtn0 + k], k == hotButton());

    return changed_;
}

void SettingsPanel::compose(Canvas& out) const
{
    out.clear(rgb(0, 0, 0, 0));
    // bottom to top
    std::vector<int> order = { kLayerBase, kLayerTabs };
    for (int i = 0; i <= kMaxRows; ++i) order.push_back(kLayerHint0 + i);
    for (int i = 0; i < kMaxRows; ++i) order.push_back(kLayerRow0 + i);
    for (int i = 0; i < kMaxRows; ++i) order.push_back(kLayerHotRow0 + i);
    for (int i = 0; i < kMaxTabs; ++i) order.push_back(kLayerHotTab0 + i);
    for (int i = 0; i < 2; ++i) order.push_back(kLayerHotBtn0 + i);
    for (int idx : order)
    {
        const Layer& l = layers_[idx];
        if (l.visible && l.plane == 0) out.blit(l.canvas, (int)l.x, (int)l.y);
    }
}

} // namespace menu
