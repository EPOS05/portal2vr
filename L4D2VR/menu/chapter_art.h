// The chapter pictures Portal 2's own menu shows: materials/vgui/chapters/chapterN.vtf, loose or inside pak01.
#pragma once
#include "tga.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace menu {

inline std::string readPart(const std::string& path, size_t offset, size_t size)
{
    std::ifstream in(path, std::ios::binary);
    std::string s(size, '\0');
    if (!in.seekg((std::streamoff)offset) || !in.read(&s[0], (std::streamsize)size)) return {};
    return s;
}

// A file out of <dir>/pak01_dir.vpk (version 1 or 2). Empty if it is not there.
inline std::string readVpk(const std::string& dir, const std::string& folder, const std::string& name, const std::string& ext)
{
    std::ifstream in(dir + "/pak01_dir.vpk", std::ios::binary);
    auto number = [&](int bytes) { uint32_t v = 0; in.read(reinterpret_cast<char*>(&v), bytes); return v; };
    if (number(4) != 0x55aa1234u) return {};
    const uint32_t version = number(4), treeSize = number(4);
    const size_t header = version == 2 ? 28 : 12;
    in.seekg((std::streamoff)header);
    auto word = [&] { std::string s; std::getline(in, s, '\0'); return s; };
    for (std::string e = word(); in && !e.empty(); e = word())
        for (std::string f = word(); in && !f.empty(); f = word())
            for (std::string n = word(); in && !n.empty(); n = word())
            {
                number(4);                                          // crc
                const uint32_t preload = number(2), archive = number(2), offset = number(4), length = number(4);
                number(2);                                          // terminator
                std::string data(preload, '\0');
                if (preload) in.read(&data[0], preload);
                if (e != ext || f != folder || n != name) continue;
                if (length > (16u << 20)) return {};
                if (!length) return data;
                char part[32];
                std::snprintf(part, sizeof(part), "/pak01_%03u.vpk", archive);
                return data + (archive == 0x7fff ? readPart(dir + "/pak01_dir.vpk", header + treeSize + offset, length)
                                                 : readPart(dir + part, offset, length));
            }
    return {};
}

// The largest picture of a one-frame .vtf (the last thing in the file): DXT1, DXT5 or plain 24/32 bits.
inline bool decodeVtf(const std::string& d, Picture& out)
{
    if (d.size() < 64 || d.compare(0, 4, std::string("VTF\0", 4)) != 0) return false;
    const uint8_t* u = reinterpret_cast<const uint8_t*>(d.data());
    const int w = u[16] | u[17] << 8, h = u[18] | u[19] << 8, format = u[52];
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048) return false;
    const bool dxt = format == 13 || format == 15;
    const size_t block = format == 13 ? 8 : 16;
    const int bytes = format == 3 ? 3 : 4;
    if (!dxt && format != 0 && format != 3 && format != 12 && format != 16) return false;
    const size_t size = dxt ? (size_t)((w + 3) / 4) * ((h + 3) / 4) * block : (size_t)w * h * bytes;
    if (d.size() < size + 64) return false;
    const uint8_t* p = u + d.size() - size;
    out.width = w;
    out.height = h;
    out.rgba.assign((size_t)w * h * 4, 255);
    if (!dxt)
    {
        const bool bgr = format != 0;
        for (size_t i = 0; i < (size_t)w * h; ++i)
            for (int c = 0; c < 3; ++c) out.rgba[i * 4 + c] = p[i * bytes + (bgr ? 2 - c : c)];
        return true;
    }
    for (int by = 0; by < h; by += 4)
        for (int bx = 0; bx < w; bx += 4, p += block)
        {
            const uint8_t* q = p + block - 8;                       // the colour half
            const int c0 = q[0] | q[1] << 8, c1 = q[2] | q[3] << 8;
            int col[4][3] = { { (c0 >> 11) * 255 / 31, ((c0 >> 5) & 63) * 255 / 63, (c0 & 31) * 255 / 31 },
                              { (c1 >> 11) * 255 / 31, ((c1 >> 5) & 63) * 255 / 63, (c1 & 31) * 255 / 31 } };
            const bool four = format == 15 || c0 > c1;
            for (int c = 0; c < 3; ++c)
            {
                col[2][c] = four ? (2 * col[0][c] + col[1][c]) / 3 : (col[0][c] + col[1][c]) / 2;
                col[3][c] = four ? (col[0][c] + 2 * col[1][c]) / 3 : 0;
            }
            for (int i = 0; i < 16; ++i)
            {
                const int x = bx + i % 4, y = by + i / 4, pick = (q[4 + i / 4] >> (2 * (i % 4))) & 3;
                if (x >= w || y >= h) continue;
                for (int c = 0; c < 3; ++c) out.rgba[((size_t)y * w + x) * 4 + c] = (uint8_t)col[pick][c];
            }
        }
    return true;
}

// Textures are padded to a power of two: cut off a plain strip at the right and bottom.
inline void trimPadding(Picture& p)
{
    // only strips in the corner's colour count, and never more than half the picture
    const std::vector<uint8_t> corner(p.rgba.end() - 4, p.rgba.end());
    auto padding = [&](int x, int y, int dx, int dy, int count) {
        for (int i = 0; i < count; ++i)
        {
            const uint8_t* q = &p.rgba[((size_t)(y + i * dy) * p.width + x + i * dx) * 4];
            for (int c = 0; c < 3; ++c)
                if (std::abs(q[c] - corner[c]) > 8) return false;
        }
        return true;
    };
    int w = p.width, h = p.height;
    while (h > p.height / 2 && padding(0, h - 1, 1, 0, w)) --h;
    while (w > p.width / 2 && padding(w - 1, 0, 0, 1, h)) --w;
    std::vector<uint8_t> cut((size_t)w * h * 4);
    for (int y = 0; y < h; ++y) std::memcpy(&cut[(size_t)y * w * 4], &p.rgba[(size_t)y * p.width * 4], (size_t)w * 4);
    p.rgba.swap(cut);
    p.width = w;
    p.height = h;
}

// chapter counts from 0
inline bool loadChapterArt(const std::string& gameDir, int chapter, Picture& out)
{
    if (chapter < 0) return false;
    const std::string name = "chapter" + std::to_string(chapter + 1);
    std::ifstream loose(gameDir + "/materials/vgui/chapters/" + name + ".vtf", std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(loose)), std::istreambuf_iterator<char>());
    if (data.empty()) data = readVpk(gameDir, "materials/vgui/chapters", name, "vtf");
    if (!decodeVtf(data, out)) return false;
    trimPadding(out);
    return true;
}

} // namespace menu
