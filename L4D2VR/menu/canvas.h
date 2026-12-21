// Tiny software renderer used by the in-game VR settings panel.
//
// Why not GDI/GDI+/D3D? The panel is uploaded to SteamVR as a plain RGBA image, and keeping the renderer
// free of Windows headers means the exact same code runs (and is unit-tested / previewed) on any machine.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace menu {

struct Color
{
    uint8_t r = 0, g = 0, b = 0, a = 255;
};

inline Color rgb(int r, int g, int b, int a = 255)
{
    return Color{ (uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a };
}

Color mix(Color a, Color b, float t);

enum class Align { Left, Center, Right };

// A TrueType font (data must outlive the Font). Glyph bitmaps are cached per size / sub-pixel offset.
class Font
{
public:
    Font(const unsigned char* data, unsigned size);
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    struct Glyph
    {
        int w = 0, h = 0, xoff = 0, yoff = 0;
        float advance = 0;
        std::vector<uint8_t> alpha;
    };

    const Glyph& glyph(int codepoint, float px, int subpixel);
    float advance(int codepoint, float px);
    float capHeight(float px);
    bool valid() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::unordered_map<uint64_t, Glyph> cache_;
};

class Canvas
{
public:
    Canvas(int w = 1, int h = 1);
    void resize(int w, int h);
    int width() const { return w_; }
    int height() const { return h_; }
    const uint8_t* data() const { return px_.data(); }   // RGBA8, rows top to bottom
    size_t byteSize() const { return px_.size(); }

    void clear(Color c);

    // Everything drawn after this is shifted by (-ox, -oy), so a small canvas can show one slice of a bigger layout
    // while the drawing code keeps using the big layout's coordinates.
    void setOrigin(float ox, float oy) { ox_ = ox; oy_ = oy; }

    // Source-over copy of another canvas with its top left at (dx, dy). Used by the preview to stack the layers.
    void blit(const Canvas& src, int dx, int dy);

    // Darkens a band `depth` px wide just inside the rectangle (the shaded edges of the game's panels), in one pass.
    void shadeEdges(float x, float y, float w, float h, int depth, int maxAlpha);

    // Shapes are anti-aliased with a signed-distance coverage estimate.
    void fillRoundRect(float x, float y, float w, float h, float radius, Color c);
    void fillRoundRectGradient(float x, float y, float w, float h, float radius, Color top, Color bottom);
    void strokeRoundRect(float x, float y, float w, float h, float radius, float thickness, Color c);
    void fillCircle(float cx, float cy, float r, Color c);
    void strokeCircle(float cx, float cy, float r, float thickness, Color c);
    void line(float x0, float y0, float x1, float y1, float thickness, Color c);

    // `y` is the vertical centre of the capital letters (so labels line up with icons).
    void text(Font& font, const std::string& s, float x, float y, float px, Color c,
              Align align = Align::Left, float tracking = 0.f);
    float textWidth(Font& font, const std::string& s, float px, float tracking = 0.f);

private:
    void blend(int x, int y, Color c, float coverage);
    int w_, h_;
    float ox_ = 0.f, oy_ = 0.f;
    std::vector<uint8_t> px_;
};

} // namespace menu
