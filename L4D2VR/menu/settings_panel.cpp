#include "settings_panel.h"
#include "font_data.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace menu {

namespace {

// The game's own menus: light translucent panel, near-black text, the hovered row is a dark bar with white text.
const Color kPanel   = rgb(222, 223, 224, 244);
const Color kPanelLo = rgb(0, 0, 0, 70);
const Color kInk     = rgb(34, 36, 38);
const Color kInkDim  = rgb(120, 124, 128);
const Color kBarCol  = rgb(58, 58, 59, 255);
const Color kWhite   = rgb(250, 250, 250);
const Color kWhiteDim= rgb(170, 176, 182);
const Color kChanged = rgb(22, 112, 178);
const Color kBtnCol  = rgb(205, 207, 209, 240);
const Color kBtnHot  = rgb(250, 250, 250, 250);

constexpr float kTitleH = 92.f;                    // the white title tab on top of the panel
constexpr float kTitleW = 400.f;
constexpr float kPanelTop = 92.f, kPanelBottom = 676.f;
constexpr float kTabsY = 106.f, kTabH = 52.f;
constexpr float kRowsTop = 176.f, kRowH = 60.f, kRowStride = 64.f;
constexpr float kHintY = 640.f;
constexpr float kButtonsY = 700.f;
constexpr float kHintH = 40.f;
constexpr float kMargin = 0.f;
constexpr float kPad = 34.f;
constexpr float kInnerRight = SettingsPanel::kWidth - kPad - 14.f;

float measure(Font& f, const std::string& s, float px, float tracking)
{
    Canvas tmp(1, 1);
    return tmp.textWidth(f, s, px, tracking);
}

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

Item button(const char* action, const char* label, const char* hint, const char* caption)
{
    Item i; i.kind = Item::Button; i.key = action; i.label = label; i.hint = hint; i.unit = caption; return i;
}

} // namespace

SettingsPanel::SettingsPanel(SettingsHost* host) : host_(host)
{
    pages_ = {
        { "COMFORT", {
            toggle("SnapTurning", "Snap turning", "Turn in fixed steps instead of smoothly. Easier on the stomach.", false),
            number("SnapTurnAngle", "Snap turn angle", "How many degrees one snap turn rotates you.", 45, 15, 90, 5, 0, "\xB0"),
            number("TurnSpeed", "Smooth turn speed", "How fast the view rotates when snap turning is off.", 0.15, 0.02, 1.0, 0.01, 2),
            toggle("6DOF", "Positional tracking", "Follow your head position, not only where you look.", true),
            number("VignetteWalking", "Walking vignette", "Darkens the edges while you walk with the stick. 0 is off.", 0, 0, 1, 0.1, 1),
            number("VignetteAfterPortal", "Portal vignette", "Darkens the edges while a tilted view turns upright.", 1, 0, 1, 0.1, 1),
        } },
        { "CONTROLS", {
            toggle("LeftHanded", "Left-handed", "Portal gun in the left hand.", false),
            choice("AimMode", "Aim indicator", "What shows where the portal gun is pointing.", 2,
                   { { 0, "None" }, { 1, "Dot" }, { 2, "Laser" } }),
            button("recenter", "Recenter", "Reset where you stand in the game world.", "RECENTER"),
            toggle("RoomScale", "Room-scale walking", "Walking in your room moves you in the game.", true),
            toggle("RoomScalePortals", "Walk through portals", "Peek, shoot and walk through portals in your room.", true),
            number("CrosshairSize", "Aim dot size", "Size of the dot when the aim indicator is set to Dot.", 1.0, 0.1, 5.0, 0.1, 1),
        } },
        { "WEAPON", {
            number("ViewmodelPosCustomOffsetX", "Gun position X", "Nudge the portal gun in your hand.", 0, -10, 10, 0.1, 1),
            number("ViewmodelPosCustomOffsetY", "Gun position Y", "Nudge the portal gun in your hand.", 0, -10, 10, 0.1, 1),
            number("ViewmodelPosCustomOffsetZ", "Gun position Z", "Nudge the portal gun in your hand.", 0, -10, 10, 0.1, 1),
            number("ViewmodelAngCustomOffsetX", "Gun angle X", "Rotate the portal gun, in degrees.", 0, -180, 180, 1, 0, "\xB0"),
            number("ViewmodelAngCustomOffsetY", "Gun angle Y", "Rotate the portal gun, in degrees.", 0, -180, 180, 1, 0, "\xB0"),
            number("ViewmodelAngCustomOffsetZ", "Gun angle Z", "Rotate the portal gun, in degrees.", 0, -180, 180, 1, 0, "\xB0"),
            toggle("GunCollision", "Gun collision", "Walls stop the gun in your hand.", true),
        } },
        { "VISUALS", {
            number("VRScale", "World scale", "Bigger number = you feel smaller. Default 43.2.", 43.2, 20, 80, 0.5, 1),
            number("IPDScale", "IPD scale", "Distance between the eyes. 1.00 is your real IPD.", 1.0, 0.5, 1.5, 0.05, 2),
            choice("AntiAliasing", "Anti-aliasing", "Smoother edges, slower. Applies the next time the game starts.", 0,
                   { { 0, "Off" }, { 2, "2x" }, { 4, "4x" }, { 8, "8x" } }),
            toggle("RenderWindow", "Desktop mirror", "Renders the game a third time for the monitor. Costs performance.", false),
            toggle("ApplyPitchAndRollPortalRotationOffset", "Tilt through portals",
                   "The view tilts with the exit portal, then levels out. Can cause nausea.", false),
            toggle("SteadyGun", "Steady gun", "No gun bob or trailing.", true),
        } },
    };
    for (const Page& pg : pages_)
        if ((int)pg.items.size() > kMaxRows) std::abort();      // a page needs a layer per row

    if ((int)pages_.size() > kMaxTabs) std::abort();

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
    for (int i = 0; i <= kMaxRows; ++i) layers_[kLayerHint0 + i].kind = Layer::Hint;
    buildLayout();
}

void SettingsPanel::setPage(int index)
{
    index = std::max(0, std::min((int)pages_.size() - 1, index));
    if (index == page_) return;
    page_ = index;
    hover_ = rowHover_ = pressed_ = -1;
    buildLayout();
    // everything except the big background: a page change must not re-send 3.4 MB
    invalidate();
}

// Values may have changed behind our back (config reloaded) or the panel was just opened. Everything is drawn again,
// but only pictures that really differ from what the host already has are marked for upload (see commit()).
void SettingsPanel::invalidate()
{
    tabsDirty_ = hotTabsDirty_ = hintsDirty_ = hotBtnsDirty_ = true;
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

void SettingsPanel::buildLayout()
{
    hits_.clear();

    // tabs
    const float gap = 10.f, left = kPad, right = kWidth - kPad;
    const float tabW = (right - left - gap * (pages_.size() - 1)) / pages_.size();
    for (size_t t = 0; t < pages_.size(); ++t)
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
        }
    }

    hits_.push_back({ Hit::Close, 0, kButtonsY, 170, 54, -1, 0 });
    hits_.push_back({ Hit::ResetPage, 186, kButtonsY, 290, 54, -1, 0 });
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
}

void SettingsPanel::pointerLeave()
{
    hover_ = rowHover_ = -1;
    pressed_ = -1;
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
        return;
    }
    double v = host_->get(it.key) + dir * it.step;
    double p = std::pow(10.0, it.decimals + 1);
    v = std::round(v * p) / p;
    v = std::max(it.min, std::min(it.max, v));
    host_->set(it.key, v);
}

void SettingsPanel::resetPage()
{
    for (const Item& it : pages_[page_].items)
        if (it.kind != Item::Button) host_->set(it.key, it.def);
    rowsDirty_ = hotRowsDirty_ = 0xFFFFFFFFu;
}

void SettingsPanel::activate(int hit, bool)
{
    const Hit& h = hits_[hit];
    switch (h.type)
    {
    case Hit::Tab: setPage(h.item); break;
    case Hit::ResetPage: resetPage(); break;
    case Hit::Close: host_->action("close"); break;
    case Hit::Minus: stepNumber(pages_[page_].items[h.item], -1); markRow(h.item); break;
    case Hit::Plus: stepNumber(pages_[page_].items[h.item], +1); markRow(h.item); break;
    case Hit::Toggle:
    {
        const Item& it = pages_[page_].items[h.item];
        host_->set(it.key, host_->get(it.key) > 0.5 ? 0.0 : 1.0);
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
        host_->action(pages_[page_].items[h.item].key);
        markRow(h.item);
        break;
    }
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

// The game's panels: light grey, a faint 150px grid, shaded towards the edges.
void gamePanel(Canvas& c, float x, float y, float w, float h, Color base)
{
    c.fillRoundRect(x, y, w, h, 0, base);
    for (float gx = x + 150; gx < x + w - 1; gx += 150) c.line(gx, y, gx, y + h, 1.4f, rgb(0, 0, 0, 13));
    for (float gy = y + 150; gy < y + h - 1; gy += 150) c.line(x, gy, x + w, gy, 1.4f, rgb(0, 0, 0, 13));
    c.shadeEdges(x, y, w, h, 22, 75);
}

void gameButton(Canvas& c, const SettingsPanel::Hit& h, const std::string& label, bool hot, bool down, Font& bold)
{
    Color top = down ? rgb(150, 152, 154) : (hot ? rgb(246, 247, 248) : rgb(214, 216, 218));
    Color bot = down ? rgb(176, 178, 180) : (hot ? rgb(206, 208, 210) : rgb(168, 170, 172));
    c.fillRoundRectGradient(h.x, h.y, h.w, h.h, 0, top, bot);
    c.strokeRoundRect(h.x, h.y, h.w, h.h, 0, 2, rgb(52, 54, 56));
    c.text(bold, label, h.x + h.w / 2, h.y + h.h / 2 - 2, 30, rgb(20, 22, 24), Align::Center, 1.f);
}

} // namespace

void SettingsPanel::drawTab(Canvas& c, bool hot)
{
    Font& bold = fontBold();
    c.clear(rgb(0, 0, 0, 0));
    if (hot) { c.fillRoundRect(0, 0, kTabWidth, kTabHeight, 0, kBarCol); }
    else gamePanel(c, 0, 0, kTabWidth, kTabHeight, kPanel);
    c.strokeRoundRect(0, 0, kTabWidth, kTabHeight, 0, 2, rgb(40, 42, 44, 200));
    c.text(bold, "VR SETTINGS", 36, kTabHeight / 2 - 2, 46, hot ? kWhite : kInk, Align::Left, 1.f);
    arrow(c, kTabWidth - 44, kTabHeight / 2.f, true, 15, hot ? kWhite : kInk);
}

int SettingsPanel::hotRow() const
{
    const int n = (int)pages_[page_].items.size();
    int row = -1;
    if (hover_ >= 0 && hits_[hover_].type != Hit::Tab && hits_[hover_].item >= 0) row = hits_[hover_].item;
    else if (!(hover_ >= 0 && hits_[hover_].type == Hit::Tab)) row = rowHover_;
    return row >= 0 && row < n ? row : -1;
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
    if (hits_[hover_].type == Hit::ResetPage) return 1;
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
    Canvas& c = l.canvas;
    Font& bold = fontBold();
    const float W = kWidth;

    const float titleW = c.textWidth(bold, "VR SETTINGS", 62, 1.f) + 70;
    gamePanel(c, 0, kPanelTop, W, kPanelBottom - kPanelTop, kPanel);
    gamePanel(c, 0, 0, titleW, kTitleH + 1, kPanel);                       // title tab on top of the panel
    c.text(bold, "VR SETTINGS", 34, kTitleH / 2 + 6, 62, kInk, Align::Left, 1.f);

    for (const Hit& h : hits_)
    {
        if (h.type == Hit::ResetPage) gameButton(c, h, "USE DEFAULTS", false, false, bold);
        if (h.type == Hit::Close) gameButton(c, h, "BACK", false, false, bold);
    }
    commit(l);
}

// One page name; `hot` = pointer on it. The open page is underlined.
static void drawTabLabel(Canvas& c, const SettingsPanel::Hit& h, const std::string& title, bool active, bool hot, Font& bold)
{
    c.text(bold, title, h.x + h.w / 2, h.y + h.h / 2 - 3, 30, active || hot ? kInk : kInkDim, Align::Center, 1.5f);
    if (active) c.fillRoundRect(h.x + 18, h.y + h.h - 4, h.w - 36, 4, 0, kInk);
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
    const Hit::Type type = which == 0 ? Hit::Close : Hit::ResetPage;
    for (const Hit& h : hits_)
        if (h.type == type)
        {
            setRect(l, h.x, h.y, h.w, h.h);
            gameButton(l.canvas, h, which == 0 ? "BACK" : "USE DEFAULTS", true, hotBtnDown_[which] != 0, fontBold());
            commit(l);
        }
}

// index 0..kMaxRows-1: the help text of that row; kMaxRows: the line shown when nothing is pointed at.
void SettingsPanel::drawHintLayer(int index)
{
    Layer& l = layers_[kLayerHint0 + index];
    setRect(l, 0, kHintY - kHintH / 2, kWidth, kHintH);
    const auto& items = pages_[page_].items;
    const std::string hint = index < (int)items.size() ? items[index].hint
                                                       : "Point at an option and pull the trigger. Hold an arrow to go faster.";
    l.canvas.text(fontMedium(), hint, kPad, kHintY, 25, kInkDim);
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

    if (rowHot) c.fillRoundRect(0, top, kWidth, kRowH, 0, kBarCol);
    else c.line(0, top + kRowStride - 2, kWidth, top + kRowStride - 2, 1.5f, rgb(0, 0, 0, 16));
    c.text(reg, it.label, kPad, top + kRowH / 2 - 2, 37, rowHot ? kWhite : kInk);

    // Like the game: the value sits on the right, right aligned, while the row is idle. Under the pointer it moves
    // into the middle of a cell with an arrow on each side (the cell the minus / plus hit areas cover).
    const float cy = top + kRowH / 2;
    const Color ink = rowHot ? kWhite : kInk;
    const float cellCentre = kInnerRight - 150.f;
    const float leftArrowX = kInnerRight - 264.f, rightArrowX = kInnerRight - 36.f;

    if (it.kind != Item::Button)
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
            arrow(c, leftArrowX, cy, false, 12, atMin ? rgb(110, 112, 114) : (leftDown ? rgb(86, 190, 240) : kWhite));
            arrow(c, rightArrowX, cy, true, 12, atMax ? rgb(110, 112, 114) : (rightDown ? rgb(86, 190, 240) : kWhite));
            c.text(reg, text, cellCentre, cy - 2, 37, kWhite, Align::Center);
        }
        else
            c.text(reg, text, kInnerRight, cy - 2, 37, changed ? kChanged : ink, Align::Right);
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
    if (baseDirty_) { drawBase(); baseDirty_ = false; }
    if (tabsDirty_) { drawTabs(); tabsDirty_ = false; }
    if (hotTabsDirty_)
    {
        for (int t = 0; t < (int)pages_.size(); ++t) drawHotTabLayer(t);
        hotTabsDirty_ = false;
    }
    if (hotBtnsDirty_) { drawHotBtnLayer(0); drawHotBtnLayer(1); hotBtnsDirty_ = false; }
    if (hintsDirty_)
    {
        for (int i = 0; i < n; ++i) drawHintLayer(i);
        drawHintLayer(kMaxRows);
        hintsDirty_ = false;
    }
    // Holding + or - changes a value many times a second. Two things keep that from flooding SteamVR with pictures:
    //  - the idle copy of the row under the pointer is covered by the pointed-at one anyway, so it is only redrawn
    //    (once) when the pointer leaves the row;
    //  - while an arrow repeats, the pointed-at row is redrawn a few times a second, and once more when it is let go.
    const bool repeating = pressed_ >= 0 && pressed_ == hover_ && now_ - pressedAt_ > 0.45;
    const int hot = hotRow();
    for (int i = 0; i < n; ++i)
    {
        const unsigned bit = 1u << i;
        if ((rowsDirty_ & bit) && i != hot) { drawRowLayer(i); rowsDirty_ &= ~bit; }
        if (hotRowsDirty_ & bit)
        {
            if (repeating && i == hot && now_ - lastHotDraw_[i] < 0.25) continue;
            drawHotRowLayer(i);
            lastHotDraw_[i] = now_;
            hotRowsDirty_ &= ~bit;
        }
    }
    if (n < kMaxRows) { rowsDirty_ &= (1u << n) - 1u; hotRowsDirty_ &= (1u << n) - 1u; }

    // what is on screen: pointing at something only shows and hides pictures that are already there
    show(layers_[kLayerBase], true);
    show(layers_[kLayerTabs], true);
    for (int i = 0; i < kMaxRows; ++i)
    {
        show(layers_[kLayerRow0 + i], i < n);
        show(layers_[kLayerHotRow0 + i], i < n && i == hotRow());
        show(layers_[kLayerHint0 + i], i < n && i == hotRow());
    }
    show(layers_[kLayerHint0 + kMaxRows], hotRow() < 0);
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
        if (l.visible) out.blit(l.canvas, (int)l.x, (int)l.y);
    }
}

} // namespace menu
