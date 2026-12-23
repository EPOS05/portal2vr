// The change between the main menu and a dialog, done as Portal 2's own menu does it: the old screen stays where it
// is until a diagonal of square tiles reaches it, then each tile turns over to the new screen, showing black around
// itself while it does. Opening sweeps from the top left, going back from the top right.
// No Windows here, so it can be rendered and looked at on any machine.
#pragma once
#include "canvas.h"
#include "tga.h"
#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

namespace menu {

constexpr int kTile = 138;                  // one square of the dialog's grid

// `from` and `to` are the two screens (same size), `t` runs from 0 to 1. `out` is one tile bigger than them on every
// side, as the tiles reach past the dialog. It is blue first (video_texture.h).
inline void transitionFrame(const Canvas &from, const Canvas &to, float t, bool closing, Picture &out)
{
    constexpr float kTurn = 0.3f;            // the part of the whole time one tile takes
    const int w = from.width(), h = from.height();
    const int cols = (w + kTile - 1) / kTile + 2, rows = (h + kTile - 1) / kTile + 2;
    out.width = w + 2 * kTile;
    out.height = h + 2 * kTile;
    out.rgba.assign((size_t)out.width * out.height * 4, 0);

    // which cells hold something, of either screen and of the dialog alone
    std::vector<uint8_t> any(cols * rows, 0), dialog(cols * rows, 0);
    const Canvas &plate = closing ? from : to;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const int cell = (y / kTile + 1) * cols + x / kTile + 1;
            const size_t at = ((size_t)y * w + x) * 4 + 3;
            if (plate.data()[at]) any[cell] = dialog[cell] = 1;
            else if (from.data()[at] || to.data()[at]) any[cell] = 1;
        }

    // the tiles that turn: those, and one all around the dialog
    std::vector<uint8_t> turns = any;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
            if (dialog[r * cols + c])
                for (int j = std::max(0, r - 1); j <= std::min(rows - 1, r + 1); ++j)
                    for (int i = std::max(0, c - 1); i <= std::min(cols - 1, c + 1); ++i)
                        turns[j * cols + i] = 1;

    auto diagonal = [&](int c, int r) { return (closing ? cols - 1 - c : c) + r; };
    int first = cols + rows, last = 0;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
            if (turns[r * cols + c])
            {
                first = std::min(first, diagonal(c, r));
                last = std::max(last, diagonal(c, r));
            }

    // Drawn on a few cores, as the game itself keeps only one busy and this has to fit in between two of its frames.
    // Each thread takes every so-many'th tile; tiles never overlap.
    const int parts = std::max(1, std::min(4, (int)std::thread::hardware_concurrency() - 1));
    auto draw = [&](int part) {
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
        {
            if (!turns[r * cols + c] || (r * cols + c) % parts != part) continue;
            const float start = (1.f - kTurn) * (diagonal(c, r) - first) / std::max(1, last - first);
            const float p = std::min(1.f, std::max(0.f, (t - start) / kTurn));
            const bool turning = p > 0.f && p < 1.f;

            // half a turn about the upright middle line: the old screen on the first half, the new on the second
            const Canvas &face = p < 0.5f ? from : to;
            const float angle = p * 3.14159265f;
            const float wide = std::fabs(std::cos(angle));
            const float lean = 0.22f * std::sin(angle);                     // the far edge looks shorter
            const float light = 0.25f + 0.75f * wide;
            // what has nothing on it turns as a black tile, with a black side showing; the scene stays visible around it
            // (fainter for the tiles around the dialog that have nothing on them at all)
            const float dark = std::sin(angle) * std::sin(angle) * (any[r * cols + c] ? 0.95f : 0.6f);
            const float edge = 0.3f * std::sin(angle) * kTile;

            const int x0 = (c - 1) * kTile, y0 = (r - 1) * kTile;          // in the screens' coordinates
            if (!turning)                   // lying flat: a plain copy, which most tiles are on any frame
            {
                const int left = std::max(0, x0), right = std::min(w, x0 + kTile);
                for (int y = std::max(0, y0); y < std::min(h, y0 + kTile); ++y)
                {
                    const uint8_t *s = face.data() + ((size_t)y * w + left) * 4;
                    uint8_t *d = &out.rgba[((size_t)(y + kTile) * out.width + left + kTile) * 4];
                    for (int x = left; x < right; ++x, s += 4, d += 4)
                    {
                        if (!s[3]) continue;
                        d[0] = s[2];
                        d[1] = s[1];
                        d[2] = s[0];
                        d[3] = s[3];
                    }
                }
                continue;
            }
            const float half = std::max(0.5f, wide * kTile / 2), middle = kTile / 2.f;
            const float centre = middle - edge / 2;                         // of the face; its side is to the right

            for (int j = 0; j < kTile; ++j)
            {
                uint8_t *d = &out.rgba[((size_t)(y0 + kTile + j) * out.width + (x0 + kTile)) * 4];
                if (y0 + kTile + j >= out.height) break;
                for (int i = 0; i < kTile && x0 + kTile + i < out.width; ++i, d += 4)
                {
                    const float u = (i + 0.5f - centre) / half;             // -1..1 across the tile's face
                    int sx = -1, sy = -1;
                    if (std::fabs(u) <= 1.f)
                    {
                        const float side = p < 0.5f ? (1.f + u) / 2 : (1.f - u) / 2;
                        const float tall = kTile * (1.f - lean * side);
                        const float v = (j + 0.5f - middle) / tall + 0.5f;
                        if (v >= 0.f && v < 1.f)
                        {
                            sx = x0 + std::min(kTile - 1, (int)((u + 1.f) / 2 * kTile));
                            sy = y0 + (int)(v * kTile);
                        }
                    }
                    const uint8_t *s = sx >= 0 && sy >= 0 && sx < w && sy < h
                                           ? face.data() + ((size_t)sy * w + sx) * 4 : nullptr;
                    const float own = s ? s[3] / 255.f : 0.f;
                    const float from_face = i + 0.5f - (centre + half);
                    const bool on = (std::fabs(u) <= 1.f && std::fabs(j + 0.5f - middle) < kTile * (1.f - lean / 2) / 2) ||
                                    (from_face > 0.f && from_face < edge && std::fabs(j + 0.5f - middle) < kTile * (1.f - lean) / 2);
                    const float alpha = own + (on ? dark * (1.f - own) : 0.f);
                    if (alpha <= 0.f) continue;
                    const float k = own * light / alpha;                    // over black
                    if (s)
                    {
                        d[0] = (uint8_t)(s[2] * k);
                        d[1] = (uint8_t)(s[1] * k);
                        d[2] = (uint8_t)(s[0] * k);
                    }
                    d[3] = (uint8_t)(alpha * 255.f + 0.5f);
                }
            }
        }
    };
    std::vector<std::thread> helpers;
    for (int part = 1; part < parts; ++part) helpers.emplace_back(draw, part);
    draw(0);
    for (std::thread &helper : helpers) helper.join();
}

} // namespace menu
