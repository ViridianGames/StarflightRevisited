#include <cmath>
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
    if (m_HasSplash)
        UnloadTexture(m_Splash);
    m_HasSplash = false;
}

void TitleState::OnEnter()
{
    if (m_HasSplash)
        return;
    std::string status;
    if (!LoadStarflightArt(status))
        return;
    const Starflight::ArtItem* splash = g_starflightArt.Find("SPLASH");
    if (!splash)
        return;
    m_Splash = PictureToTexture(splash->picture);
    m_HasSplash = true;
}

void TitleState::OnExit()
{
}

void TitleState::Update()
{
    // Any key goes on to the start-up warning, as in the original. P, O and A
    // open the development tools; ESC quits.
    const int key = GetKeyPressed();
    if (key == KEY_P)
        g_StateMachine->MakeStateTransition(STATE_PLANETSCANSTATE);
    else if (key == KEY_O)
        g_StateMachine->MakeStateTransition(STATE_OBJECTTREESTATE);
    else if (key == KEY_A)
        g_StateMachine->MakeStateTransition(STATE_ARTSTATE);
    else if (key == KEY_ESCAPE)
        g_Engine->m_Done = true;
    else if (key != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        g_StateMachine->MakeStateTransition(STATE_WARNINGSTATE);
}

void TitleState::DrawShortcuts(float y) const
{
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const std::string prompt = "PRESS ANY KEY";
    const float promptWidth = MeasureTextEx(*g_font, prompt.c_str(), g_fontDrawSize, 1).x;
    DrawOutlinedText(g_font, prompt, Vector2{ std::floor((screenW - promptWidth) * 0.5f), y - 4.0f },
                     g_fontDrawSize, 1, WHITE);

    const std::string tools = "Tools:  P planet scan   O object tree   A original art";
    const float toolsWidth = MeasureTextEx(*g_smallFont, tools.c_str(), g_smallFontDrawSize, 1).x;
    DrawOutlinedText(g_smallFont, tools, Vector2{ std::floor((screenW - toolsWidth) * 0.5f), y + 10.0f },
                     g_smallFontDrawSize, 1, DARKGRAY);
}

void TitleState::Draw()
{
    ClearBackground(BLACK);

    // The original title picture: 160 x 200, each pixel twice as wide as it is
    // tall, so 320 x 200 at its own size, centred across and set a little high
    // to leave room for the shortcuts below it.
    if (m_HasSplash)
    {
        constexpr float kWidth = 320.0f;
        constexpr float kHeight = 200.0f;
        const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
        const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
        const float top = std::floor((screenH - kHeight) * 0.5f) - 10.0f;
        const Rectangle dest{ std::floor((screenW - kWidth) * 0.5f), top, kWidth, kHeight };
        DrawTexturePro(m_Splash, Rectangle{ 0, 0, static_cast<float>(m_Splash.width), static_cast<float>(m_Splash.height) },
                       dest, Vector2{ 0, 0 }, 0.0f, WHITE);
        DrawShortcuts(top + kHeight + (screenH - top - kHeight - g_smallFontDrawSize) * 0.5f);
        return;
    }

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

    DrawShortcuts(static_cast<float>(g_Engine->m_RenderHeight) - SHORTCUT_BOTTOM_MARGIN - g_smallFontDrawSize);
}
