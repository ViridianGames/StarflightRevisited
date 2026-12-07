#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Starflight 1's pictures, icons and fonts, decoded from the player's data.
//
// Everything is in the game's low-resolution space: 160 x 200 pixels, each
// pixel twice as wide as it is tall on a 320 x 200 screen. Colours are EGA
// palette indexes (0-15); the data stores CGA values, mapped through the
// colour tables in STARFLT.COM as the game does in EGA mode.
//
// Formats (all bitmaps are 16-bit little-endian words read from bit 15 down,
// filling rows left to right, top to bottom, without padding between rows):
//
//   Layered picture  u16 total length, u8 height, u8 width, u8 layer count,
//                    then layers. A layer is u16 length (header included),
//                    u8 colour, u8 kind, then a run list (kind != 0) or a
//                    bitmap (kind 0). Starport, aliens, medical picture.
//   Run list         u16 count, then that many run lengths: even runs paint,
//                    odd runs skip, wrapping at the end of each row. Crew race
//                    outlines (54 x 100) and ship outlines (41 x 55).
//   Screen           160 x 200, 4 bits a pixel (high nibble first), bottom
//                    row first. Title screen and credits.
//   Frames           u8 height, u8 width, u8 frame count, then per frame a
//                    colour byte and a bitmap. Star icons on the galaxy map.
//   Map icon         two layers of colour byte + 8 x 8 bitmap (18 bytes).
//   Fonts            the FONTS file holds three: 3 x 5, a proportional 7-high
//                    font, and 9-high capitals.

namespace Starflight {

class DataArchive;

constexpr int8_t kTransparent = -1;

struct Picture
{
    int width = 0;
    int height = 0;
    std::vector<int8_t> pixels; // EGA index, or kTransparent; rows top to bottom

    void Resize(int w, int h);
    int8_t At(int x, int y) const { return pixels[static_cast<size_t>(y * width + x)]; }
    void Set(int x, int y, int color);
};

struct Glyph
{
    int width = 0;               // 0: the font has no such character
    int advance = 0;             // pixels to the next character
    std::vector<uint8_t> bits;   // width * height, 1 = set, rows top to bottom
};

struct Font
{
    int height = 0;
    std::array<Glyph, 96> glyphs; // characters 0x20 to 0x7F

    const Glyph* Find(char c) const;
};

struct ArtItem
{
    std::string name;
    std::string group;
    Picture picture;
};

class ArtLibrary
{
public:
    bool Build(const DataArchive& data);

    const std::vector<ArtItem>& Items() const { return m_items; }
    const ArtItem* Find(const std::string& name) const;
    const Font& GetFont(int number) const { return m_fonts[static_cast<size_t>(number - 1)]; } // 1, 2 or 3
    const std::string& LastError() const { return m_error; }

private:
    void Add(const std::string& group, const std::string& name, Picture picture);

    std::vector<ArtItem> m_items;
    std::array<Font, 3> m_fonts;
    std::string m_error;
};

// Decoders. Each returns false if the data is too short for what it describes.
bool DecodeLayered(const DataArchive& data, const uint8_t* bytes, int size, Picture& out);
bool DecodeRunList(const uint8_t* bytes, int size, int width, int height, int color, Picture& out);
bool DecodeScreen(const DataArchive& data, const uint8_t* bytes, int size, Picture& out);
bool DecodeFrames(const DataArchive& data, const uint8_t* bytes, int size, Picture& out);
bool DecodeMapIcon(const DataArchive& data, const uint8_t* bytes, Picture& out); // 18 bytes
bool DecodeFonts(const uint8_t* bytes, int size, std::array<Font, 3>& out);

} // namespace Starflight
