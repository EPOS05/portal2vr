// The few VGUI calls the VR menus need: which of Portal 2's menus is up, and play one of its menu sounds.
//
// Adapted from Portal 2 VR Enriched (https://github.com/oxenar7/portal2-vr-enriched, GPL v3): the vtable slots and
// their signatures are from its portal2_vgui.h, the panel search from its vr_options_menu.cpp.
// Every slot is compared with the code seen in the game before it is ever called. On any mismatch (a game update)
// Ready() stays false, so the VR pause menu is off and Portal 2's own menu works as before.
#pragma once

// Which of the game's own menus is on screen.
enum class GameMenu { None, Pause, Main };

class VguiAbi
{
public:
    bool Init(void *surface, void *panel);
    bool Ready() const { return m_Ready; }
    // None while loading, or while one of the game's question boxes is up (so that it can be seen and answered).
    // `inGame` = a level is running. Call on the game thread.
    GameMenu MenuShown(bool inGame) const;
    bool Loading() const { return m_Loading; }      // as of the last MenuShown
    void PlayUiSound(const char *file) const;

private:
    void *m_Surface = nullptr;
    void *m_Panel = nullptr;
    bool m_Ready = false;
    mutable bool m_Loading = false;
};
