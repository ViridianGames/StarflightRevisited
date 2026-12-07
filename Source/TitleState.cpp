#include <string>

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"

#include "GameGlobals.h"

using namespace std;

namespace
{
    constexpr int STAR_COUNT = 220;
    constexpr unsigned int STAR_SEED = 1986;
    constexpr float TITLE_FONT_DRAW_SIZE = 36.0f;
    constexpr float TITLE_LINE_SPACING = 2.0f;
    constexpr float SHORTCUT_BOTTOM_MARGIN = 10.0f;
    constexpr float SHORTCUT_LINE_SPACING = 4.0f;

    void DrawOutlinedTextCentered(
        const std::shared_ptr<Font>& font,
        const std::string& text,
        float centerX,
        float y,
        float fontSize,
        int spacing,
        Color color)
    {
        if (!font)
            return;

        const Vector2 textSize = MeasureTextEx(*font, text.c_str(), fontSize, spacing);
        DrawOutlinedText(font, text, Vector2{ centerX - textSize.x * 0.5f, y }, fontSize, spacing, color);
    }
}

void TitleState::Init(const std::string& /*configfile*/)
{
    // A fixed starfield in the EGA greys and white, the same every run.
    const Color shades[] = { DARKGRAY, GRAY, LIGHTGRAY, WHITE };
    unsigned int seed = STAR_SEED;
    auto next = [&seed]()
    {
        seed = seed * 1103515245u + 12345u;
        return (seed >> 16) & 0x7fff;
    };

    m_Stars.clear();
    m_Stars.reserve(STAR_COUNT);
    for (int i = 0; i < STAR_COUNT; ++i)
    {
        Star star;
        star.m_Position.x = static_cast<float>(next() % static_cast<unsigned int>(g_Engine->m_RenderWidth));
        star.m_Position.y = static_cast<float>(next() % static_cast<unsigned int>(g_Engine->m_RenderHeight));
        star.m_Color = shades[next() % 4];
        m_Stars.push_back(star);
    }
}

void TitleState::Shutdown()
{
}

void TitleState::OnEnter()
{
}

void TitleState::OnExit()
{
}

void TitleState::Update()
{
    if (IsKeyPressed(KEY_P))
        g_StateMachine->MakeStateTransition(STATE_PLANETSCANSTATE);

    if (IsKeyPressed(KEY_ESCAPE))
        g_Engine->m_Done = true;
}

void TitleState::Draw()
{
    ClearBackground(BLACK);
    for (const Star& star : m_Stars)
        DrawPixelV(star.m_Position, star.m_Color);

    const float titleCenterX = static_cast<float>(g_Engine->m_RenderWidth) * 0.5f;
    const float titleCenterY = static_cast<float>(g_Engine->m_RenderHeight) * 0.33f;
    const float titleLineHeight = TITLE_FONT_DRAW_SIZE + TITLE_LINE_SPACING;
    const float titleBlockHeight = titleLineHeight * 2.0f;
    const float titleStartY = titleCenterY - titleBlockHeight * 0.5f;

    DrawOutlinedTextCentered(
        g_font,
        "Starflight",
        titleCenterX,
        titleStartY,
        TITLE_FONT_DRAW_SIZE,
        1,
        WHITE);
    DrawOutlinedTextCentered(
        g_font,
        "Revisited",
        titleCenterX,
        titleStartY + titleLineHeight,
        TITLE_FONT_DRAW_SIZE,
        1,
        WHITE);

    const float shortcutLineHeight = g_smallFontDrawSize + SHORTCUT_LINE_SPACING;
    const std::string shortcuts[] = {
        "P: planet mercator scan",
        "ESC: quit"
    };
    const float shortcutBlockHeight = shortcutLineHeight * static_cast<float>(std::size(shortcuts));
    const float shortcutStartY = static_cast<float>(g_Engine->m_RenderHeight)
        - SHORTCUT_BOTTOM_MARGIN
        - shortcutBlockHeight;
    const float screenCenterX = static_cast<float>(g_Engine->m_RenderWidth) * 0.5f;

    for (size_t i = 0; i < std::size(shortcuts); ++i)
    {
        DrawOutlinedTextCentered(
            g_smallFont,
            shortcuts[i],
            screenCenterX,
            shortcutStartY + shortcutLineHeight * static_cast<float>(i),
            g_smallFontDrawSize,
            1,
            WHITE);
    }
}
