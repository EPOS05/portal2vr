#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#include "canvas.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace menu {

Color mix(Color a, Color b, float t)
{
    t = std::max(0.f, std::min(1.f, t));
    auto m = [&](uint8_t x, uint8_t y) { return (uint8_t)std::lround(x + (y - x) * t); };
    return Color{ m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a) };
}

// ------------------------------------------------------------------ Font
struct Font::Impl
{
    stbtt_fontinfo info{};
    bool ok = false;
};

Font::Font(const unsigned char* data, unsigned) : impl_(new Impl)
{
    impl_->ok = stbtt_InitFont(&impl_->info, data, stbtt_GetFontOffsetForIndex(data, 0)) != 0;
}
Font::~Font() = default;
bool Font::valid() const { return impl_->ok; }

float Font::advance(int cp, float px)
{
    if (!impl_->ok) return px * 0.5f;
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&impl_->info, cp, &adv, &lsb);
    return adv * stbtt_ScaleForPixelHeight(&impl_->info, px);
}

float Font::capHeight(float px)
{
    if (!impl_->ok) return px * 0.7f;
    int x0, y0, x1, y1;
    if (!stbtt_GetCodepointBox(&impl_->info, 'H', &x0, &y0, &x1, &y1)) return px * 0.7f;
    return (y1 - y0) * stbtt_ScaleForPixelHeight(&impl_->info, px);
}

const Font::Glyph& Font::glyph(int cp, float px, int subpixel)
{
    uint64_t key = ((uint64_t)cp << 32) | ((uint64_t)(px * 16.f + 0.5f) << 4) | (uint64_t)(subpixel & 15);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;

    Glyph g;
    if (impl_->ok)
    {
        float scale = stbtt_ScaleForPixelHeight(&impl_->info, px);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&impl_->info, cp, &adv, &lsb);
        g.advance = adv * scale;
        int x0, y0, x1, y1;
        float shiftX = subpixel / 4.0f;
        stbtt_GetCodepointBitmapBoxSubpixel(&impl_->info, cp, scale, scale, shiftX, 0, &x0, &y0, &x1, &y1);
        g.w = std::max(0, x1 - x0);
        g.h = std::max(0, y1 - y0);
        g.xoff = x0;
        g.yoff = y0;
        if (g.w && g.h)
        {
            g.alpha.assign((size_t)g.w * g.h, 0);
            stbtt_MakeCodepointBitmapSubpixel(&impl_->info, g.alpha.data(), g.w, g.h, g.w, scale, scale, shiftX, 0, cp);
        }
    }
    return cache_.emplace(key, std::move(g)).first->second;
}

// ------------------------------------------------------------------ Canvas
Canvas::Canvas(int w, int h) { resize(w, h); }

void Canvas::resize(int w, int h)
{
    w_ = std::max(1, w);
    h_ = std::max(1, h);
    px_.assign((size_t)w_ * h_ * 4, 255);
}

void Canvas::clear(Color c)
{
    // one pixel, then ever longer copies of what is already filled: much quicker than pixel by pixel
    px_[0] = c.r; px_[1] = c.g; px_[2] = c.b; px_[3] = c.a;
    for (size_t done = 4; done < px_.size(); done *= 2)
        std::memcpy(&px_[done], &px_[0], std::min(done, px_.size() - done));
}

void Canvas::blend(int x, int y, Color c, float coverage)
{
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    float a = coverage * (c.a / 255.f);
    if (a <= 0.f) return;
    uint8_t* p = &px_[((size_t)y * w_ + x) * 4];
    // "source over" on non-premultiplied RGBA, so translucent panels work (alpha 255 behaves as before)
    float da = p[3] / 255.f;
    float oa = a + da * (1.f - a);
    if (oa <= 0.f) return;
    float k = a / oa;
    p[0] = (uint8_t)(p[0] + (c.r - p[0]) * k + 0.5f);
    p[1] = (uint8_t)(p[1] + (c.g - p[1]) * k + 0.5f);
    p[2] = (uint8_t)(p[2] + (c.b - p[2]) * k + 0.5f);
    p[3] = (uint8_t)(oa * 255.f + 0.5f);
}

static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

// Signed distance (pixels, negative inside) from point (px,py) to a rounded rectangle.
static inline float sdRoundRect(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = std::fabs(px - cx) - (hw - r);
    float qy = std::fabs(py - cy) - (hh - r);
    float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - r;
}

void Canvas::fillRoundRectGradient(float x, float y, float w, float h, float radius, Color top, Color bottom)
{
    x -= ox_; y -= oy_;
    radius = std::min(radius, std::min(w, h) / 2);
    int x0 = std::max(0, (int)std::floor(x) - 1), x1 = std::min(w_ - 1, (int)std::ceil(x + w) + 1);
    int y0 = std::max(0, (int)std::floor(y) - 1), y1 = std::min(h_ - 1, (int)std::ceil(y + h) + 1);
    float cx = x + w / 2, cy = y + h / 2;
    for (int py = y0; py <= y1; ++py)
    {
        Color row = mix(top, bottom, h > 0 ? (py + 0.5f - y) / h : 0.f);
        for (int px = x0; px <= x1; ++px)
        {
            float sd = sdRoundRect(px + 0.5f, py + 0.5f, cx, cy, w / 2, h / 2, radius);
            blend(px, py, row, clamp01(0.5f - sd));
        }
    }
}

void Canvas::fillRoundRect(float x, float y, float w, float h, float radius, Color c)
{
    fillRoundRectGradient(x, y, w, h, radius, c, c);
}

void Canvas::strokeRoundRect(float x, float y, float w, float h, float radius, float t, Color c)
{
    x -= ox_; y -= oy_;
    radius = std::min(radius, std::min(w, h) / 2);
    int x0 = std::max(0, (int)std::floor(x) - 2), x1 = std::min(w_ - 1, (int)std::ceil(x + w) + 2);
    int y0 = std::max(0, (int)std::floor(y) - 2), y1 = std::min(h_ - 1, (int)std::ceil(y + h) + 2);
    float cx = x + w / 2, cy = y + h / 2;
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
        {
            float sd = sdRoundRect(px + 0.5f, py + 0.5f, cx, cy, w / 2, h / 2, radius);
            float d = std::fabs(sd + t / 2) - t / 2;      // distance from the border's centre line
            blend(px, py, c, clamp01(0.5f - d));
        }
}

void Canvas::blit(const Canvas& src, int dx, int dy)
{
    const int x0 = std::max(0, -dx), x1 = std::min(src.w_, w_ - dx);
    const int y0 = std::max(0, -dy), y1 = std::min(src.h_, h_ - dy);
    for (int y = y0; y < y1; ++y)
    {
        const uint8_t* s = &src.px_[((size_t)y * src.w_ + x0) * 4];
        uint8_t* d = &px_[((size_t)(y + dy) * w_ + x0 + dx) * 4];
        for (int x = x0; x < x1; ++x, s += 4, d += 4)
        {
            if (!s[3]) continue;
            if (s[3] == 255 || !d[3]) std::memcpy(d, s, 4);       // nothing to mix: by far the most pixels
            else blend(x + dx, y + dy, Color{ s[0], s[1], s[2], 255 }, s[3] / 255.f);
        }
    }
}

void Canvas::shadeEdges(float x, float y, float w, float h, int depth, int maxAlpha)
{
    x -= ox_; y -= oy_;
    const int x0 = std::max(0, (int)std::floor(x)), x1 = std::min(w_, (int)std::ceil(x + w));
    const int y0 = std::max(0, (int)std::floor(y)), y1 = std::min(h_, (int)std::ceil(y + h));
    for (int py = y0; py < y1; ++py)
    {
        const float dy = std::min(py + 0.5f - y, y + h - (py + 0.5f));
        for (int px = x0; px < x1; ++px)
        {
            const float d = std::min(std::min(px + 0.5f - x, x + w - (px + 0.5f)), dy);
            if (d >= depth) { px = std::max(px, (int)std::floor(x + w - depth) - 1); continue; }     // skip the middle of the row
            const float t = 1.f - d / depth;
            blend(px, py, Color{ 0, 0, 0, 255 }, clamp01(maxAlpha / 255.f * t * t));
        }
    }
}

void Canvas::fillCircle(float cx, float cy, float r, Color c)
{
    cx -= ox_; cy -= oy_;
    int x0 = std::max(0, (int)std::floor(cx - r) - 1), x1 = std::min(w_ - 1, (int)std::ceil(cx + r) + 1);
    int y0 = std::max(0, (int)std::floor(cy - r) - 1), y1 = std::min(h_ - 1, (int)std::ceil(cy + r) + 1);
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
        {
            float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            blend(px, py, c, clamp01(0.5f - (std::sqrt(dx * dx + dy * dy) - r)));
        }
}

void Canvas::strokeCircle(float cx, float cy, float r, float t, Color c)
{
    cx -= ox_; cy -= oy_;
    int x0 = std::max(0, (int)std::floor(cx - r - t) - 1), x1 = std::min(w_ - 1, (int)std::ceil(cx + r + t) + 1);
    int y0 = std::max(0, (int)std::floor(cy - r - t) - 1), y1 = std::min(h_ - 1, (int)std::ceil(cy + r + t) + 1);
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
        {
            float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            float d = std::fabs(std::sqrt(dx * dx + dy * dy) - r) - t / 2;
            blend(px, py, c, clamp01(0.5f - d));
        }
}

void Canvas::line(float x0f, float y0f, float x1f, float y1f, float t, Color c)
{
    x0f -= ox_; x1f -= ox_; y0f -= oy_; y1f -= oy_;
    float pad = t / 2 + 2;
    int x0 = std::max(0, (int)std::floor(std::min(x0f, x1f) - pad)), x1 = std::min(w_ - 1, (int)std::ceil(std::max(x0f, x1f) + pad));
    int y0 = std::max(0, (int)std::floor(std::min(y0f, y1f) - pad)), y1 = std::min(h_ - 1, (int)std::ceil(std::max(y0f, y1f) + pad));
    float vx = x1f - x0f, vy = y1f - y0f, len2 = vx * vx + vy * vy;
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
        {
            float qx = px + 0.5f - x0f, qy = py + 0.5f - y0f;
            float u = len2 > 0 ? clamp01((qx * vx + qy * vy) / len2) : 0.f;
            float dx = qx - vx * u, dy = qy - vy * u;
            blend(px, py, c, clamp01(0.5f - (std::sqrt(dx * dx + dy * dy) - t / 2)));
        }
}

float Canvas::textWidth(Font& font, const std::string& s, float px, float tracking)
{
    float w = 0;
    size_t n = 0;
    for (unsigned char ch : s) { w += font.advance(ch, px) + tracking; ++n; }
    return n ? w - tracking : 0.f;
}

void Canvas::text(Font& font, const std::string& s, float x, float y, float px, Color c, Align align, float tracking)
{
    x -= ox_; y -= oy_;
    if (!font.valid()) return;
    float total = textWidth(font, s, px, tracking);
    float pen = align == Align::Left ? x : align == Align::Center ? x - total / 2 : x - total;
    float baseline = y + font.capHeight(px) / 2;
    for (unsigned char ch : s)
    {
        int sub = (int)std::floor((pen - std::floor(pen)) * 4.f) & 3;
        const Font::Glyph& g = font.glyph(ch, px, sub);
        int gx = (int)std::floor(pen) + g.xoff;
        int gy = (int)std::floor(baseline + 0.5f) + g.yoff;
        for (int j = 0; j < g.h; ++j)
            for (int i = 0; i < g.w; ++i)
            {
                uint8_t a = g.alpha[(size_t)j * g.w + i];
                if (a) blend(gx + i, gy + j, c, a / 255.f);
            }
        pen += g.advance + tracking;
    }
}

} // namespace menu
