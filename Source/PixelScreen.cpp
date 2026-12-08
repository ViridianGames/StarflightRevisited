#include "PixelScreen.h"

#include "StarflightData.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

PixelScreen::~PixelScreen()
{
    if (m_HasTexture && IsWindowReady())
        UnloadTexture(m_Texture);
}

void PixelScreen::Clear(int color)
{
    m_Pixels.fill(static_cast<uint8_t>(color & 0x0F));
}

int PixelScreen::Get(int x, int y) const
{
    if (!Inside(x, y))
        return 0;
    return m_Pixels[static_cast<size_t>((kHeight - 1 - y) * kWidth + x)];
}

void PixelScreen::Set(int x, int y, int color)
{
    if (Inside(x, y))
        At(x, y) = static_cast<uint8_t>(color & 0x0F);
}

void PixelScreen::Xor(int x, int y, int color)
{
    if (Inside(x, y))
        At(x, y) = static_cast<uint8_t>((At(x, y) ^ color) & 0x0F);
}

void PixelScreen::Bitmap(const uint8_t* bits, int width, int height, int x, int top, int color, bool xorMode)
{
    for (int i = 0; i < width * height; ++i)
    {
        const int word = bits[(i / 16) * 2] | (bits[(i / 16) * 2 + 1] << 8);
        if ((word & (1 << (15 - i % 16))) == 0)
            continue;
        if (xorMode)
            Xor(x + i % width, top - i / width, color);
        else
            Set(x + i % width, top - i / width, color);
    }
}

void PixelScreen::Line(int x1, int y1, int x2, int y2, int color, bool xorMode)
{
    const int dx = std::abs(x2 - x1);
    const int dy = std::abs(y2 - y1);
    const int sx = x1 < x2 ? 1 : -1;
    const int sy = y1 < y2 ? 1 : -1;
    int error = dx - dy;
    for (;;)
    {
        if (xorMode)
            Xor(x1, y1, color);
        else
            Set(x1, y1, color);
        if (x1 == x2 && y1 == y2)
            break;
        const int twice = error * 2;
        if (twice > -dy)
        {
            error -= dy;
            x1 += sx;
        }
        if (twice < dx)
        {
            error += dx;
            y1 += sy;
        }
    }
}

void PixelScreen::Fill(int left, int bottom, int right, int top, int color)
{
    for (int y = bottom; y <= top; ++y)
    {
        for (int x = left; x <= right; ++x)
            Set(x, y, color);
    }
}

void PixelScreen::XorBlock(int x, int top, int width, int height, int color)
{
    for (int row = 0; row < height; ++row)
    {
        for (int column = 0; column < width; ++column)
            Xor(x + column, top - row, color);
    }
}

int PixelScreen::Text(const Starflight::Font& font, int x, int top, const std::string& text, int color, bool xorMode)
{
    for (char c : text)
    {
        const Starflight::Glyph* glyph = font.Find(c);
        if (!glyph)
            continue;
        for (int row = 0; row < font.height; ++row)
        {
            for (int column = 0; column < glyph->width; ++column)
            {
                if (!glyph->bits[static_cast<size_t>(row * glyph->width + column)])
                    continue;
                if (xorMode)
                    Xor(x + column, top - row, color);
                else
                    Set(x + column, top - row, color);
            }
        }
        x += glyph->advance;
    }
    return x;
}

void PixelScreen::Picture(const Starflight::Picture& picture, int x, int top)
{
    for (int row = 0; row < picture.height; ++row)
    {
        for (int column = 0; column < picture.width; ++column)
        {
            const int color = picture.At(column, row);
            if (color != Starflight::kTransparent)
                Set(x + column, top - row, color);
        }
    }
}

void PixelScreen::CopyBlock(int fromLeft, int fromTop, int fromRight, int fromBottom, int toLeft, int toTop)
{
    const int width = fromRight - fromLeft;
    const int height = fromTop - fromBottom + 1;
    if (width <= 0 || height <= 0)
        return;
    std::vector<uint8_t> block(static_cast<size_t>(width * height));
    for (int row = 0; row < height; ++row)
    {
        for (int column = 0; column < width; ++column)
            block[static_cast<size_t>(row * width + column)] = static_cast<uint8_t>(Get(fromLeft + column, fromTop - row));
    }
    for (int row = 0; row < height; ++row)
    {
        for (int column = 0; column < width; ++column)
            Set(toLeft + column, toTop - row, block[static_cast<size_t>(row * width + column)]);
    }
}

void PixelScreen::Draw(Vector2 origin)
{
    std::vector<Color> rgba(m_Pixels.size());
    for (size_t i = 0; i < m_Pixels.size(); ++i)
    {
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
        Starflight::DataArchive::EgaIndexToRgb(m_Pixels[i], r, g, b);
        rgba[i] = Color{ r, g, b, 255 };
    }
    if (!m_HasTexture)
    {
        Image image{ rgba.data(), kWidth, kHeight, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        m_Texture = LoadTextureFromImage(image);
        SetTextureFilter(m_Texture, TEXTURE_FILTER_POINT);
        m_HasTexture = true;
    }
    else
    {
        UpdateTexture(m_Texture, rgba.data());
    }
    DrawTexturePro(m_Texture, Rectangle{ 0, 0, static_cast<float>(kWidth), static_cast<float>(kHeight) },
                   Rectangle{ origin.x, origin.y, kWidth * 2.0f, static_cast<float>(kHeight) }, Vector2{ 0, 0 }, 0.0f,
                   WHITE);
}
