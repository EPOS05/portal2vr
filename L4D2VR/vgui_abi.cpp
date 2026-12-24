// See vgui_abi.h.
#include "vgui_abi.h"
#include <Windows.h>
#include <cstdint>
#include <cstring>
#include "mod_log.h"
#include <utility>
#include <vector>

namespace
{
struct Slot
{
    int index;
    const char *signature;      // hex bytes, "?" = any
};

constexpr Slot kGetEmbeddedPanel{ 9, "8B 81 54 02 00 00 C3" };
constexpr Slot kPlaySound{ 80, "55 8B EC 8B 81 ? 02 01 00 85 C0 74 09" };
constexpr Slot kGetPopupCount{ 81, "8B 81 6C 02 00 00 C3" };
constexpr Slot kGetPopup{ 82, "55 8B EC 8B 81 60 02 00 00 8B 4D 08 8B 04 88 5D C2" };
constexpr Slot kIsVisible{ 15, "55 8B EC 8B 4D 08 8B 01 8B 50 64 FF D2 5D C2 04 00" };
constexpr Slot kGetChildCount{ 17, "55 8B EC 8B 4D 08 8B 01 8B 50 70 FF D2 5D C2 04 00" };
constexpr Slot kGetChild{ 18, "55 8B EC 8B 4D 08 8B 01 8B 55 0C 8B 40 74" };
constexpr Slot kGetName{ 36, "55 8B EC 8B 4D 08 8B 01 8B 90 8C 00 00 00 FF D2" };

bool Readable(const void *address, size_t length)
{
    MEMORY_BASIC_INFORMATION info{};
    if (!address || !VirtualQuery(address, &info, sizeof(info)) || info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    const auto end = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
    return reinterpret_cast<uintptr_t>(address) + length <= end;
}

bool Verify(void *object, const Slot &slot)
{
    if (!Readable(object, sizeof(void *)))
        return false;
    void **table = *reinterpret_cast<void ***>(object);
    if (!Readable(table + slot.index, sizeof(void *)))
        return false;
    const uint8_t *code = static_cast<const uint8_t *>(table[slot.index]);
    size_t offset = 0;
    for (const char *p = slot.signature; *p; )
    {
        if (*p == ' ') { ++p; continue; }
        if (!Readable(code + offset, 1))
            return false;
        if (*p == '?') { ++p; ++offset; continue; }
        auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'A' + 10; };
        if (code[offset] != nibble(p[0]) * 16 + nibble(p[1]))
        {
            modLog("hooks", "warning: VR menus off, VGUI slot " + std::to_string(slot.index) + " does not match this game version");
            return false;
        }
        p += 2;
        ++offset;
    }
    return true;
}

template <typename Return, typename... Args>
Return Call(void *object, int index, Args... args)
{
    using Function = Return(__thiscall *)(void *, Args...);
    return reinterpret_cast<Function>((*reinterpret_cast<void ***>(object))[index])(object, args...);
}
} // namespace

bool VguiAbi::Init(void *surface, void *panel)
{
    m_Ready = false;
    if (!surface || !panel)
        return false;
    for (const Slot &slot : { kGetEmbeddedPanel, kPlaySound, kGetPopupCount, kGetPopup })
        if (!Verify(surface, slot))
            return false;
    for (const Slot &slot : { kIsVisible, kGetChildCount, kGetChild, kGetName })
        if (!Verify(panel, slot))
            return false;
    m_Surface = surface;
    m_Panel = panel;
    m_Ready = true;
    return true;
}

GameMenu VguiAbi::MenuShown(bool inGame) const
{
    if (!m_Ready)
        return GameMenu::None;
    bool pause = false, mainMenu = false, loading = false, question = false;
    int budget = 4096;
    static std::vector<std::pair<uintptr_t, int>> stack;
    const int popups = Call<int>(m_Surface, kGetPopupCount.index);
    for (int root = -1; root < popups && budget > 0; ++root)
    {
        stack.clear();
        stack.emplace_back(root < 0 ? Call<uintptr_t>(m_Surface, kGetEmbeddedPanel.index)
                                    : Call<uintptr_t>(m_Surface, kGetPopup.index, root), 0);
        while (!stack.empty() && budget-- > 0)
        {
            const auto [panel, depth] = stack.back();
            stack.pop_back();
            if (!panel || !Call<bool>(m_Panel, kIsVisible.index, panel))
                continue;
            if (const char *name = Call<const char *>(m_Panel, kGetName.index, panel))
            {
                if (std::strcmp(name, "InGameMainMenu") == 0) pause = true;
                else if (std::strcmp(name, "MainMenu") == 0) mainMenu = true;
                else if (std::strcmp(name, "LoadingProgress") == 0) loading = true;
                else if (std::strcmp(name, "GenericConfirmation") == 0) question = true;
            }
            if (depth >= 16)
                continue;
            const int children = Call<int>(m_Panel, kGetChildCount.index, panel);
            for (int i = 0; i < children; ++i)
                stack.emplace_back(Call<uintptr_t>(m_Panel, kGetChild.index, panel, i), depth + 1);
        }
    }
    m_Loading = loading;
    if (loading || question)
        return GameMenu::None;
    if (pause && inGame && !mainMenu)
        return GameMenu::Pause;
    // a pause screen left behind after leaving a level counts as the main menu too
    return mainMenu || pause ? GameMenu::Main : GameMenu::None;
}

void VguiAbi::PlayUiSound(const char *file) const
{
    if (m_Ready)
        Call<void>(m_Surface, kPlaySound.index, file);
}
