#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "GameGlobals.h"

#include "raylib.h"
#include "rlgl.h"

using namespace std;

namespace
{
    void PreparePixelFont(Font& font)
    {
        if (font.texture.id == 0)
        {
            return;
        }

        SetTextureFilter(font.texture, TEXTURE_FILTER_POINT);
    }

    void DrawGameText(Font& font, const char* text, Vector2 position, float fontSize, int spacing, Color color)
    {
        rlDrawRenderBatchActive();
        SetTextureFilter(font.texture, TEXTURE_FILTER_POINT);
        DrawTextEx(font, text, position, fontSize, spacing, color);
    }
}

void InitGameFonts()
{
    g_font = make_shared<Font>(LoadFontEx("Fonts/softsquare.ttf", FONT_TEXTURE_LOAD_SIZE, nullptr, 0));
    PreparePixelFont(*g_font);

    g_smallFont = make_shared<Font>(LoadFontEx("Fonts/littleleague.ttf", SMALL_FONT_TEXTURE_LOAD_SIZE, nullptr, 0));
    PreparePixelFont(*g_smallFont);
}

void ShutdownGameFonts()
{
    if (g_font)
    {
        UnloadFont(*g_font);
        g_font.reset();
    }

    if (g_smallFont)
    {
        UnloadFont(*g_smallFont);
        g_smallFont.reset();
    }
}

void DrawOutlinedText(std::shared_ptr<Font> font, const std::string& text, Vector2 position, float fontSize, int spacing, Color color)
{
	if (!font)
	{
		return;
	}

	const int x = static_cast<int>(floorf(position.x + 0.5f));
	const int y = static_cast<int>(floorf(position.y + 0.5f));
	const Color outline = Color{ 0, 0, 0, color.a };

	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x - 1), static_cast<float>(y) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x + 1), static_cast<float>(y) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x), static_cast<float>(y - 1) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x), static_cast<float>(y + 1) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x), static_cast<float>(y) }, fontSize, spacing, color);
}

void DrawParagraph(std::shared_ptr<Font> font, const std::string& text, Vector2 position, float maxwidth, float fontSize, int spacing, Color color, bool outlined)
{
	std::istringstream iss(text);
	std::string word;
	std::vector<std::string> lines;
	float lineWidth = 0;

	string rawline;
	string line;
	while (getline(iss, rawline))
	{
		std::stringstream lineStream(rawline);
		while (lineStream >> word)
		{
			int currentLineWidth = MeasureTextEx(*font, (line + word).c_str(), fontSize, spacing).x;
			if (currentLineWidth > maxwidth)
			{
				lines.push_back(line);
				line.clear();
				line += word + " ";
			}
			else
			{
				line += word + " ";
			}
		}

		lines.push_back(line);

		line.clear();
	}

	auto it = lines.begin();
	float y = position.y;
	while (it != lines.end())
	{
		if (outlined)
		{
			DrawOutlinedText(font, (*it).c_str(), Vector2{ position.x, y }, fontSize, spacing, color);
		}
		else
		{
			DrawTextEx(*font, (*it).c_str(), Vector2{ position.x, y }, fontSize, spacing, color);
		}
		y += fontSize * 1.2f;
		++it;
	}
}
