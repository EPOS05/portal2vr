// The in-game "VR SETTINGS" panel: what it shows, how it reacts to a pointer, and how it draws itself.
//
// This file (and settings_panel.cpp / canvas.*) deliberately know nothing about Windows, OpenVR or Source.
// vr.cpp feeds it pointer events and shows its layers() as SteamVR overlays; menu/preview.cpp draws the same
// panel to a PNG on any machine so the look can be checked without a headset.
#pragma once
#include "canvas.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace menu {

struct Item
{
    enum Kind { Toggle, Number, Choice, Button };
    Kind kind = Toggle;
    std::string key;                 // config.txt key (or the action name for a Button)
    std::string label;
    std::string hint;                // one line, shown in the footer while hovering
    double min = 0, max = 1, step = 1, def = 0;
    int decimals = 0;
    std::string unit;
    std::vector<std::pair<int, std::string>> choices;
};

struct Page
{
    std::string title;
    std::vector<Item> items;
};

// Implemented by vr.cpp: where the values live and what happens when one changes.
class SettingsHost
{
public:
    virtual ~SettingsHost() = default;
    virtual double get(const std::string& key) = 0;
    virtual void set(const std::string& key, double value) = 0;     // apply right away and save
    virtual void action(const std::string& name) = 0;               // Button items
};

// The panel is not one big picture, and pointing at something never uploads anything.
// Re-drawing and re-uploading a 1100x780 image every time the pointer moved stalled the game, and a stream of small
// uploads to SteamVR eventually left the panel frozen. So every look the panel can have is drawn once into its own
// small layer (a SteamVR overlay) and moving the pointer only shows one layer and hides another:
//   Base      the background, title and BACK / USE DEFAULTS. Drawn once.
//   Tabs      the page names.
//   Row       one layer per option row in its idle look.
//   HotRow    the same rows in their "pointed at" look (dark bar, arrows). One per row.
//   HotTab    a page name pointed at. One per page.
//   HotBtn    BACK / USE DEFAULTS pointed at.
//   Hint      the line of help text under the rows. One per row, plus a default.
// A layer's picture is only sent again when it really changed (a value, the page): the panel compares the new
// picture with the one the host already has. Layers never change size (SteamVR keeps showing the old picture,
// squeezed into the new size, when an overlay is resized).
class SettingsPanel
{
public:
    static constexpr int kWidth = 1100;
    static constexpr int kHeight = 780;
    static constexpr int kMaxRows = 8;            // the most option rows a page may have
    static constexpr int kMaxTabs = 4;            // the most pages

    struct Layer
    {
        enum Kind { Base, Tabs, Row, HotRow, HotTab, HotBtn, Hint };
        Kind kind = Row;
        float x = 0, y = 0, w = 0, h = 0;         // where it sits on the panel, in panel pixels (top left origin)
        bool visible = false;                     // should be on screen (the host shows it once its picture is up)
        bool pixels = false;                      // the picture changed: the host has to upload it, then clears this
        bool buffered = false;                    // the host keeps two overlays so a new picture is swapped in without a gap
        Canvas canvas;
        uint64_t hash = 0;                        // of the picture the host was last told about
        bool hashed = false;
    };
    static constexpr int kLayerBase = 0, kLayerTabs = 1;
    static constexpr int kLayerRow0 = 2;                              // kMaxRows layers
    static constexpr int kLayerHotRow0 = kLayerRow0 + kMaxRows;       // kMaxRows layers
    static constexpr int kLayerHotTab0 = kLayerHotRow0 + kMaxRows;    // kMaxTabs layers
    static constexpr int kLayerHotBtn0 = kLayerHotTab0 + kMaxTabs;    // 2 layers: BACK, USE DEFAULTS
    static constexpr int kLayerHint0 = kLayerHotBtn0 + 2;             // kMaxRows + 1 layers (the last is the default text)
    static constexpr int kLayerCount = kLayerHint0 + kMaxRows + 1;

    explicit SettingsPanel(SettingsHost* host);

    // Pointer in panel pixels, origin top left.
    void pointerMove(float x, float y);
    void pointerLeave();
    void pointerDown();
    void pointerUp();
    void scroll(int ticks);                    // switches page
    bool tick(double nowSeconds);              // hold-to-repeat on the +/- buttons; true if a value changed

    void invalidate();                         // values changed behind our back (config file reloaded)
    bool busy() const { return pressed_ >= 0; }  // a button is being held down on the panel
    void resendAll();                          // the host lost its pictures (new overlays): mark every drawn layer for upload

    // Redraws whatever changed. Afterwards layer(i).pixels says which layers the host has to upload (it sets it
    // back to false once it has) and layer(i).visible which ones should be on screen. Returns true if either changed.
    bool update();
    Layer& layer(int i) { return layers_[i]; }
    const Layer& layer(int i) const { return layers_[i]; }

    // Stacks every visible layer into one image (previews and tests only; the game uses the layers directly).
    void compose(Canvas& out) const;

    // "Collapsed" tab shown next to the game menu until the panel is opened (drawn once per state, see vr_settings.cpp)
    static constexpr int kTabWidth = 440;
    static constexpr int kTabHeight = 96;
    static void drawTab(Canvas& c, bool hot);

    void setPage(int index);
    int page() const { return page_; }
    const std::vector<Page>& pages() const { return pages_; }
    struct Hit
    {
        enum Type { Tab, Minus, Plus, Toggle, ChoiceOpt, Button, ResetPage, Close } type;
        float x, y, w, h;
        int item = -1;               // index into pages_[page_].items (or the tab number for Tab)
        int sub = 0;                 // ChoiceOpt: which option
    };
    const std::vector<Hit>& hits() const { return hits_; }

private:
    void buildLayout();
    int hitAt(float x, float y) const;
    void activate(int hit, bool repeat);
    void stepNumber(const Item& it, int dir);
    void resetPage();
    void markRow(int item) { if (item >= 0 && item < kMaxRows) rowsDirty_ |= 1u << item, hotRowsDirty_ |= 1u << item; }
    int hotRow() const;
    int hotTab() const;
    int hotButton() const;                      // 0 BACK, 1 USE DEFAULTS, -1 none
    int downHitFor(int row) const;

    void drawBase();
    void drawTabs();
    void drawRow(Canvas& c, int row, bool hot, int downHit);
    void drawRowLayer(int row);
    void drawHotRowLayer(int row);
    void drawHotTabLayer(int tab);
    void drawHotBtnLayer(int which);
    void drawHintLayer(int index);
    void setRect(Layer& l, float x, float y, float w, float h);
    void commit(Layer& l);                      // marks the picture as needing an upload if it differs from the last one
    void show(Layer& l, bool v);

    SettingsHost* host_;
    std::vector<Page> pages_;
    std::vector<Hit> hits_;
    std::vector<Layer> layers_;
    int page_ = 0;
    int hover_ = -1;
    int rowHover_ = -1;
    int pressed_ = -1;
    double pressedAt_ = 0, lastRepeat_ = 0, now_ = 0;
    bool changed_ = false;
    bool baseDirty_ = true, tabsDirty_ = true, hotTabsDirty_ = true, hintsDirty_ = true, hotBtnsDirty_ = true;
    unsigned rowsDirty_ = 0xFFFFFFFFu, hotRowsDirty_ = 0xFFFFFFFFu;
    int hotRowDown_[kMaxRows] = { -1, -1, -1, -1, -1, -1, -1, -1 };    // which hit a hot row layer shows as held down
    int hotBtnDown_[2] = { 0, 0 };
    double lastHotDraw_[kMaxRows] = {};          // when a pointed-at row was last redrawn (see update())
};

} // namespace menu
