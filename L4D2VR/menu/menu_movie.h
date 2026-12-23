// Plays the video Portal 2 shows behind its main menu (media/menu_actNN.bik) through the Bink library the game
// ships with. No sound: the game plays the menu music itself.
#pragma once
#include <Windows.h>
#include "tga.h"
#include <algorithm>
#include <cstdlib>

namespace menu {

class MenuMovie
{
    struct Bink { unsigned width, height, frames, frame; };     // the start of the library's own structure
    Bink *(__stdcall *open_)(const char *, unsigned) = nullptr;
    int(__stdcall *decode_)(Bink *) = nullptr;
    int(__stdcall *copy_)(Bink *, void *, int, unsigned, unsigned, unsigned, unsigned) = nullptr;
    void(__stdcall *next_)(Bink *) = nullptr;
    int(__stdcall *wait_)(Bink *) = nullptr;
    void(__stdcall *close_)(Bink *) = nullptr;
    char *(__stdcall *error_)() = nullptr;
    Bink *movie_ = nullptr;

    template <class T> bool find(HMODULE dll, const char *name, T &out)
    {
        out = reinterpret_cast<T>(GetProcAddress(dll, name));
        return out != nullptr;
    }

public:
    bool playing() const { return movie_ != nullptr; }

    // why open() failed, for the log
    std::string error() const
    {
        const char *text = error_ ? error_() : nullptr;
        return text && *text ? text : "no reason given";
    }

    bool open(const std::string &path)
    {
        close();
        HMODULE dll = GetModuleHandleA("binkw32.dll");
        if (!dll) dll = LoadLibraryA("binkw32.dll");
        if (!dll) dll = LoadLibraryA("bin\\binkw32.dll");
        if (!dll || !find(dll, "_BinkOpen@8", open_) || !find(dll, "_BinkDoFrame@4", decode_)
            || !find(dll, "_BinkCopyToBuffer@28", copy_) || !find(dll, "_BinkNextFrame@4", next_)
            || !find(dll, "_BinkWait@4", wait_) || !find(dll, "_BinkClose@4", close_))
            return false;
        find(dll, "_BinkGetError@0", error_);
        movie_ = open_(path.c_str(), 0);
        if (movie_ && (movie_->width < 16 || movie_->height < 16 || movie_->width > 4096 || movie_->height > 4096))
            close();
        return movie_ != nullptr;
    }

    void close()
    {
        if (movie_) close_(movie_);
        movie_ = nullptr;
    }

    // Keeps the movie running; call every frame. True when `out` got a new picture, faded out at its edges.
    bool step(Picture &out)
    {
        if (!movie_ || wait_(movie_)) return false;             // not time for the next frame yet
        decode_(movie_);
        const int w = (int)movie_->width, h = (int)movie_->height;
        out.width = w;
        out.height = h;
        out.rgba.resize((size_t)w * h * 4);
        copy_(movie_, out.rgba.data(), w * 4, h, 0, 0, 3);      // 3 = 32 bit, blue first (video_texture.h)
        const int ex = w / 8, ey = h / 7;
        for (int y = 0; y < h; ++y)
        {
            const int ay = (std::min)((std::min)(y, h - 1 - y) * 255 / ey, 255);
            for (int x = 0; x < w; ++x)
            {
                const int ax = (std::min)((std::min)(x, w - 1 - x) * 255 / ex, 255);
                out.rgba[((size_t)y * w + x) * 4 + 3] = (uint8_t)(ax * ay / 255);
            }
        }
        next_(movie_);                                          // wraps round to the start by itself
        return true;
    }
};

// Which of the five menu videos (and music tracks) the game's own menu uses: the act it last recorded, and act 1 when
// it has recorded none ("0"). Read from config.cfg, so have the game write that first (host_writeconfig).
inline int menuAct()
{
    std::ifstream in("portal2\\cfg\\config.cfg");
    for (std::string line; std::getline(in, line);)
        if (line.rfind("ui_lastact_played", 0) == 0)
        {
            const size_t q = line.find('"');
            const int act = q == std::string::npos ? 0 : std::atoi(line.c_str() + q + 1);
            return act >= 1 && act <= 5 ? act : 1;
        }
    return 1;
}

} // namespace menu
