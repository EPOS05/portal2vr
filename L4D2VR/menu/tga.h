// The save screenshots are plain .tga files: 24 or 32 bits, raw (type 2) or run-length packed (type 10).
#pragma once
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace menu {

struct Picture
{
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;      // top row first
};

inline bool loadTga(const std::string& path, Picture& out)
{
    if (path.empty()) return false;
    std::ifstream in(path, std::ios::binary);
    const std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (d.size() < 18 || d[1] != 0 || (d[2] != 2 && d[2] != 10) || (d[16] != 24 && d[16] != 32)) return false;
    const int w = d[12] | d[13] << 8, h = d[14] | d[15] << 8, bytes = d[16] / 8;
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048) return false;
    out.width = w;
    out.height = h;
    out.rgba.assign((size_t)w * h * 4, 255);
    const bool topFirst = (d[17] & 0x20) != 0;
    size_t at = 18u + d[0];
    int left = 0;
    bool repeat = false;
    for (int n = 0; n < w * h; ++n)
    {
        bool read = true;
        if (d[2] == 10)
        {
            if (left == 0)
            {
                if (at >= d.size()) return false;
                repeat = (d[at] & 0x80) != 0;
                left = (d[at++] & 0x7f) + 1;
            }
            else read = !repeat;
            --left;
        }
        if (!read) at -= bytes;                 // the same pixel again
        if (at + bytes > d.size()) return false;
        const int y = topFirst ? n / w : h - 1 - n / w;
        uint8_t* p = &out.rgba[((size_t)y * w + n % w) * 4];
        p[0] = d[at + 2];
        p[1] = d[at + 1];
        p[2] = d[at];
        at += bytes;
    }
    return true;
}

} // namespace menu
