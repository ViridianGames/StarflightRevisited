#include "StarflightArt.h"

#include "StarflightData.h"
#include "StarflightFields.h"

#include <algorithm>
#include <cstdio>
#include <set>

namespace Starflight {

namespace
{
    int Read16(const uint8_t* p)
    {
        return p[0] | (p[1] << 8);
    }

    // Bit 'index' of a bitmap: 16-bit little-endian words, bit 15 first.
    bool Bit(const uint8_t* bitmap, int index)
    {
        const int word = Read16(bitmap + (index / 16) * 2);
        return (word & (1 << (15 - index % 16))) != 0;
    }

    int BitmapBytes(int width, int height)
    {
        return ((width * height + 15) / 16) * 2;
    }

    void DrawBitmap(const uint8_t* bitmap, int color, Picture& out)
    {
        for (int i = 0; i < out.width * out.height; ++i)
        {
            if (Bit(bitmap, i))
                out.Set(i % out.width, i / out.width, color);
        }
    }

    // Paint a run list onto 'out' in one colour. Returns false if it runs
    // past the end of the data.
    bool DrawRuns(const uint8_t* bytes, int size, int color, Picture& out)
    {
        if (size < 2)
            return false;
        const int count = Read16(bytes);
        if (2 + count > size)
            return false;
        int x = 0;
        int y = 0;
        for (int i = 0; i < count; ++i)
        {
            const int run = bytes[2 + i];
            if (i % 2 == 0)
            {
                for (int n = 0; n < run && y < out.height; ++n)
                {
                    out.Set(x, y, color);
                    if (++x == out.width)
                    {
                        x = 0;
                        ++y;
                    }
                }
            }
            else
            {
                x += run;
                while (x >= out.width)
                {
                    x -= out.width;
                    ++y;
                }
            }
        }
        return true;
    }

    void SetGlyph(Glyph& glyph, const uint8_t* bitmap, int width, int height, int advance)
    {
        glyph.width = width;
        glyph.advance = advance;
        glyph.bits.assign(static_cast<size_t>(width * height), 0);
        for (int i = 0; i < width * height; ++i)
            glyph.bits[static_cast<size_t>(i)] = Bit(bitmap, i) ? 1 : 0;
    }

    // Every character of a font, 16 to a row, in white.
    Picture FontSheet(const Font& font)
    {
        int cellWidth = 1;
        for (const Glyph& glyph : font.glyphs)
            cellWidth = std::max(cellWidth, glyph.width + 1);
        const int cellHeight = font.height + 2;

        // Only the rows of 16 characters the font has.
        int first = 95;
        int last = 0;
        for (int c = 0; c < 96; ++c)
        {
            if (font.glyphs[static_cast<size_t>(c)].width > 0)
            {
                first = std::min(first, c / 16);
                last = std::max(last, c / 16);
            }
        }
        Picture sheet;
        sheet.Resize(16 * cellWidth, (last - first + 1) * cellHeight);
        for (int c = first * 16; c < 96; ++c)
        {
            const Glyph& glyph = font.glyphs[static_cast<size_t>(c)];
            const int left = (c % 16) * cellWidth;
            const int top = (c / 16 - first) * cellHeight;
            for (int y = 0; y < font.height; ++y)
            {
                for (int x = 0; x < glyph.width; ++x)
                {
                    if (glyph.bits[static_cast<size_t>(y * glyph.width + x)])
                        sheet.Set(left + x, top + y, 15);
                }
            }
        }
        return sheet;
    }

    // Icons of one size, 10 to a row, one pixel apart.
    Picture IconSheet(const DataArchive& data, int dirIndex)
    {
        const int count = data.RecordCount(dirIndex);
        Picture sheet;
        sheet.Resize(10 * 9 - 1, ((count + 9) / 10) * 9 - 1);
        for (int i = 0; i < count; ++i)
        {
            Picture icon;
            if (!DecodeMapIcon(data, data.RecordBytes(dirIndex, i), icon))
                continue;
            for (int y = 0; y < 8; ++y)
            {
                for (int x = 0; x < 8; ++x)
                {
                    if (icon.At(x, y) != kTransparent)
                        sheet.Set((i % 10) * 9 + x, (i / 10) * 9 + y, icon.At(x, y));
                }
            }
        }
        return sheet;
    }
}

void Picture::Resize(int w, int h)
{
    width = w;
    height = h;
    pixels.assign(static_cast<size_t>(w * h), kTransparent);
}

void Picture::Set(int x, int y, int color)
{
    if (x >= 0 && y >= 0 && x < width && y < height)
        pixels[static_cast<size_t>(y * width + x)] = static_cast<int8_t>(color);
}

const Glyph* Font::Find(char c) const
{
    const int index = static_cast<unsigned char>(c) - 0x20;
    if (index < 0 || index >= 96 || glyphs[static_cast<size_t>(index)].advance == 0)
        return nullptr;
    return &glyphs[static_cast<size_t>(index)];
}

bool DecodeLayered(const DataArchive& data, const uint8_t* bytes, int size, Picture& out)
{
    if (!bytes || size < 5)
        return false;
    out.Resize(bytes[3], bytes[2]);
    const int layers = bytes[4];
    int at = 5;
    for (int i = 0; i < layers; ++i)
    {
        if (at + 4 > size)
            return false;
        const int length = Read16(bytes + at);
        const int color = data.EgaFromCga(bytes[at + 2]);
        const bool runs = bytes[at + 3] != 0;
        if (length < 4 || at + length > size)
            return false;
        if (runs)
        {
            if (!DrawRuns(bytes + at + 4, length - 4, color, out))
                return false;
        }
        else
        {
            if (BitmapBytes(out.width, out.height) > length - 4)
                return false;
            DrawBitmap(bytes + at + 4, color, out);
        }
        at += length;
    }
    return true;
}

bool DecodeRunList(const uint8_t* bytes, int size, int width, int height, int color, Picture& out)
{
    out.Resize(width, height);
    return bytes && DrawRuns(bytes, size, color, out);
}

bool DecodeScreen(const DataArchive& data, const uint8_t* bytes, int size, Picture& out)
{
    constexpr int kWidth = 160;
    constexpr int kHeight = 200;
    if (!bytes || size < kWidth * kHeight / 2)
        return false;
    out.Resize(kWidth, kHeight);
    for (int row = 0; row < kHeight; ++row)
    {
        const uint8_t* line = bytes + row * (kWidth / 2);
        for (int x = 0; x < kWidth; ++x)
        {
            const int value = (x % 2 == 0) ? (line[x / 2] >> 4) : (line[x / 2] & 0x0F);
            out.Set(x, kHeight - 1 - row, data.EgaFromCga(value));
        }
    }
    return true;
}

bool DecodeFrames(const DataArchive& data, const uint8_t* bytes, int size, Picture& out)
{
    if (!bytes || size < 3)
        return false;
    out.Resize(bytes[1], bytes[0]);
    const int frames = bytes[2];
    const int frameBytes = 1 + BitmapBytes(out.width, out.height);
    if (3 + frames * frameBytes > size)
        return false;
    for (int i = 0; i < frames; ++i)
    {
        const uint8_t* frame = bytes + 3 + i * frameBytes;
        DrawBitmap(frame + 1, data.EgaFromCga(frame[0]), out);
    }
    return true;
}

bool DecodeMapIcon(const DataArchive& data, const uint8_t* bytes, Picture& out)
{
    if (!bytes)
        return false;
    out.Resize(8, 8);
    for (int layer = 0; layer < 2; ++layer)
    {
        const uint8_t* part = bytes + layer * 9;
        DrawBitmap(part + 1, data.EgaFromCga(part[0]), out);
    }
    return true;
}

bool DecodeFonts(const uint8_t* bytes, int size, std::array<Font, 3>& out)
{
    // Offsets inside FONTS, as the game's font words use them.
    constexpr int kSmallSymbols = 0x76;
    constexpr int kMediumGlyphs = 0x86;
    constexpr int kWidths = 0x1E8;
    constexpr int kLargeGlyphs = 0x223;
    if (!bytes || size < kLargeGlyphs + 26 * 8)
        return false;

    // Font 1: 3 x 5 for ' ' to 'Z', then four 5 x 5 symbols.
    Font& small = out[0];
    small.height = 5;
    for (int c = 0x20; c <= 0x5A; ++c)
        SetGlyph(small.glyphs[static_cast<size_t>(c - 0x20)], bytes + (c - 0x20) * 2, 3, 5, 4);
    for (int c = 0x5B; c <= 0x5E; ++c)
        SetGlyph(small.glyphs[static_cast<size_t>(c - 0x20)], bytes + kSmallSymbols + (c - 0x5B) * 4, 5, 5, 6);

    // Font 2: 7 high, proportional, ' ' to 'Z'.
    Font& medium = out[1];
    medium.height = 7;
    for (int c = 0x20; c <= 0x5A; ++c)
    {
        const int width = bytes[kWidths + c - 0x20];
        SetGlyph(medium.glyphs[static_cast<size_t>(c - 0x20)], bytes + kMediumGlyphs + (c - 0x20) * 6, width, 7, width + 1);
    }

    // Font 3: 9 high capitals, with font 2's widths.
    Font& large = out[2];
    large.height = 9;
    large.glyphs[0].advance = bytes[kWidths] + 1;
    for (int c = 0x41; c <= 0x5A; ++c)
    {
        const int width = bytes[kWidths + c - 0x20];
        SetGlyph(large.glyphs[static_cast<size_t>(c - 0x20)], bytes + kLargeGlyphs + (c - 0x41) * 8, width, 9, width + 1);
    }
    return true;
}

void ArtLibrary::Add(const std::string& group, const std::string& name, Picture picture)
{
    m_items.push_back(ArtItem{ name, group, std::move(picture) });
}

const ArtItem* ArtLibrary::Find(const std::string& name) const
{
    for (const ArtItem& item : m_items)
    {
        if (item.name == name)
            return &item;
    }
    return nullptr;
}

bool ArtLibrary::Build(const DataArchive& data)
{
    m_items.clear();
    m_error.clear();

    auto file = [&](const char* name, int* size) -> const uint8_t*
    {
        const DirEntry* entry = data.FindDir(name);
        return entry ? data.FileBytes(entry->idx, size) : nullptr;
    };
    auto fail = [&](const char* name)
    {
        m_error = std::string("Could not decode ") + name;
        return false;
    };

    int size = 0;
    const uint8_t* bytes = nullptr;
    Picture picture;

    for (const char* name : { "SPLASH", "CREDITS" })
    {
        bytes = file(name, &size);
        if (!DecodeScreen(data, bytes, size, picture))
            return fail(name);
        Add("Screens", name, picture);
    }

    // The starport is drawn as two halves, the top one above the bottom one.
    Picture top;
    Picture bottom;
    bytes = file("TPORT-PIC", &size);
    if (!DecodeLayered(data, bytes, size, top))
        return fail("TPORT-PIC");
    bytes = file("BPORT-PIC", &size);
    if (!DecodeLayered(data, bytes, size, bottom))
        return fail("BPORT-PIC");
    picture.Resize(std::max(top.width, bottom.width), top.height + bottom.height);
    for (int y = 0; y < top.height; ++y)
    {
        for (int x = 0; x < top.width; ++x)
            picture.Set(x, y, top.At(x, y));
    }
    for (int y = 0; y < bottom.height; ++y)
    {
        for (int x = 0; x < bottom.width; ++x)
            picture.Set(x, top.height + y, bottom.At(x, y));
    }
    Add("Starport", "STARPORT", picture);
    Add("Starport", "TPORT-PIC", top);
    Add("Starport", "BPORT-PIC", bottom);

    for (const char* name : { "ELO-CPIC", "GAZ-CPIC", "MEC-CPIC", "MYS-CPIC", "NOM-CPIC", "SPE-CPIC",
                              "THR-CPIC", "VEL-CPIC", "VPR-CPIC", "MIN-CPIC", "COP-CPIC", "MED-PIC" })
    {
        bytes = file(name, &size);
        if (!DecodeLayered(data, bytes, size, picture))
            return fail(name);
        Add("Comms", name, picture);
    }

    // Crew race outlines, drawn in GREY2 (colour 8).
    for (const char* name : { "HUM-PIC", "VEL-PIC", "THR-PIC", "ELO-PIC", "AND-PIC" })
    {
        bytes = file(name, &size);
        if (!DecodeRunList(bytes, size, 54, 100, data.EgaFromColorIndex(8), picture))
            return fail(name);
        Add("Crew races", name, picture);
    }

    // Ship outlines for the science screen, drawn in GREY1 (colour 7). Each
    // VESSEL record's VES-BLT is the STARB offset of its outline.
    const DirEntry* vessel = data.FindDir("VESSEL");
    const ClassLayout* vesselLayout = vessel ? FindClassLayout(vessel->idx) : nullptr;
    std::set<int> seen;
    for (int record = 1; vessel && record < data.RecordCount(vessel->idx); ++record)
    {
        const uint8_t* rec = data.RecordBytes(vessel->idx, record);
        const int offset = rec[1] | (rec[2] << 8) | (rec[3] << 16);
        if (!seen.insert(offset).second)
            continue;
        const uint8_t* outline = data.StarbBytes(offset, 2);
        const int available = kStarbSize - offset;
        if (!outline || !DecodeRunList(outline, available, 41, 55, data.EgaFromColorIndex(7), picture))
            return fail("VES-BLT");
        // Named by record and personality, e.g. "VESSEL 8 THRYNN".
        std::string name = "VESSEL " + std::to_string(record);
        if (vesselLayout && !vesselLayout->recordFields.empty())
        {
            const std::string who = FormatField(data, vesselLayout->recordFields[0], rec);
            const size_t open = who.find('(');
            if (open != std::string::npos)
                name += " " + who.substr(open + 1, who.size() - open - 2);
        }
        Add("Ships", name, picture);
    }

    for (const char* name : { "LSYSICON", "MSYSICON", "SSYSICON" })
    {
        bytes = file(name, &size);
        if (!DecodeFrames(data, bytes, size, picture))
            return fail(name);
        Add("Star icons", name, picture);
    }

    for (const char* name : { "ICON1:1", "ICON1:2", "ICON1:4" })
    {
        const DirEntry* entry = data.FindDir(name);
        if (!entry)
            return fail(name);
        Add("Map icons", name, IconSheet(data, entry->idx));
    }

    bytes = file("FONTS", &size);
    if (!DecodeFonts(bytes, size, m_fonts))
        return fail("FONTS");
    for (int i = 0; i < 3; ++i)
        Add("Fonts", "FONT " + std::to_string(i + 1), FontSheet(m_fonts[static_cast<size_t>(i)]));
    return true;
}

} // namespace Starflight
