#ifndef _PIXELSCREEN_H_
#define _PIXELSCREEN_H_

#include "StarflightArt.h"
#include "raylib.h"

#include <array>
#include <cstdint>
#include <string>

// The original's 160 x 200 screen as a grid of EGA colour indices, drawn
// with the original's own operations: lines, filled boxes, XOR blocks, text
// in its fonts and block copies. Coordinates are the original's: x from the
// left, y counting up from the bottom (y 199 is the top row). Shown on the
// real screen with each pixel twice as wide as tall.
class PixelScreen
{
public:
    static constexpr int kWidth = 160;
    static constexpr int kHeight = 200;

    PixelScreen() = default;
    ~PixelScreen();
    PixelScreen(const PixelScreen&) = delete;
    PixelScreen& operator=(const PixelScreen&) = delete;

    void Clear(int color);
    int Get(int x, int y) const;
    void Set(int x, int y, int color);
    void Xor(int x, int y, int color);

    // LLINE: from (x1, y1) to (x2, y2), both ends included. In XOR mode
    // (the original's XORMODE) each pixel is XORed with the colour.
    void Line(int x1, int y1, int x2, int y2, int color, bool xorMode = false);
    // BLT: a 1-bit bitmap (16-bit little-endian words read from the top
    // bit, rows running on without padding), 'width' x 'height', its
    // top-left at (x, top); only set bits drawn.
    void Bitmap(const uint8_t* bits, int width, int height, int x, int top, int color, bool xorMode = false);
    // A filled box, all four edges included.
    void Fill(int left, int bottom, int right, int top, int color);
    // BLT in XOR mode: a solid block 'width' wide and 'height' rows tall
    // whose top-left pixel is (x, top).
    void XorBlock(int x, int top, int width, int height, int color);
    // Text in one of the original fonts: the top of the letters at row
    // 'top', only the letters' own pixels drawn. Returns x after the text.
    int Text(const Starflight::Font& font, int x, int top, const std::string& text, int color, bool xorMode = false);
    // A decoded picture of the original's art, its top-left at (x, top);
    // transparent pixels left alone.
    void Picture(const Starflight::Picture& picture, int x, int top);
    // LCOPYBLK: copies the block from (fromLeft, fromTop) to (fromRight,
    // fromBottom) so its top-left lands on (toLeft, toTop).
    void CopyBlock(int fromLeft, int fromTop, int fromRight, int fromBottom, int toLeft, int toTop);

    // SAVE-SCR / SCR-RES: a copy of the whole screen, and putting it back.
    using Pixels = std::array<uint8_t, 160 * 200>;
    Pixels Save() const { return m_Pixels; }
    void Restore(const Pixels& pixels) { m_Pixels = pixels; }

    // Draws the screen at 'origin' (its top-left corner), 320 x 200.
    void Draw(Vector2 origin);

private:
    bool Inside(int x, int y) const { return x >= 0 && x < kWidth && y >= 0 && y < kHeight; }
    uint8_t& At(int x, int y) { return m_Pixels[static_cast<size_t>((kHeight - 1 - y) * kWidth + x)]; }

    std::array<uint8_t, kWidth * kHeight> m_Pixels{};
    Texture2D m_Texture{};
    bool m_HasTexture = false;
};

#endif
