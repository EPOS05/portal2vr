// The picture behind the VR main menu: a dim test chamber wall with a blue and an orange glow, fading into the dark.
#pragma once
#include "tga.h"
#include <algorithm>
#include <cmath>

namespace menu {

inline Picture chamberBackdrop(int w = 1024, int h = 576)
{
    Picture p;
    p.width = w;
    p.height = h;
    p.rgba.assign((size_t)w * h * 4, 255);
    const int tile = w / 12, floorY = h * 3 / 4;
    auto ease = [](float s) { s = std::max(0.f, std::min(1.f, s)); return s * s * (3 - 2 * s); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            float u = (float)x, v = (float)y;
            const bool floor = y >= floorY;
            if (floor)      // the floor tiles run towards the middle
            {
                const float depth = 1.f + (y - floorY) / 70.f;
                u = w / 2.f + (x - w / 2.f) / depth;
                v = floorY + std::log(depth) * 150.f;
            }
            const int tx = (int)std::floor(u / tile), ty = (int)std::floor(v / tile);
            const float fx = u - tx * tile, fy = v - ty * tile;
            float light = floor ? 34.f : 52.f + ((tx * 37 + ty * 91) & 7);       // every panel a little different
            if (fx < 2 || fy < 2) light -= 20;                                   // seams
            else if (fx < 4 || fy < 4) light += 9;                               // bevel
            light *= 1.f - 0.45f * std::fabs(y - floorY * 0.45f) / h;
            float c[3] = { light * 0.93f, light, light * 1.07f };
            const float tint[2][3] = { { 30, 140, 255 }, { 255, 135, 30 } };
            for (int side = 0; side < 2; ++side)
            {
                const float dx = (x - w * (side ? 0.88f : 0.12f)) / (w * 0.13f), dy = (y - h * 0.52f) / (h * 0.36f);
                const float r = std::sqrt(dx * dx + dy * dy);
                const float glow = 0.55f * std::exp(-9.f * (r - 0.6f) * (r - 0.6f));        // an oval ring, as a portal is
                for (int k = 0; k < 3; ++k) c[k] += (tint[side][k] - c[k]) * glow;
            }
            uint8_t* out = &p.rgba[((size_t)y * w + x) * 4];
            for (int k = 0; k < 3; ++k) out[k] = (uint8_t)std::max(0.f, std::min(255.f, c[k]));
            out[3] = (uint8_t)(255 * ease(std::min(x, w - 1 - x) / (w * 0.18f)) * ease(std::min(y, h - 1 - y) / (h * 0.2f)));
        }
    return p;
}

} // namespace menu
