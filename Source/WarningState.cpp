#include "WarningState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cmath>

namespace
{
    // From the original routine (POLICE.WARNING in GAME-OV): a box from text
    // row 1 to 20 and column 7 to 70, the heading on row 2, and the other
    // lines from column 10 on these rows.
    constexpr int kBoxTop = 1;
    constexpr int kBoxBottom = 20;
    constexpr int kBoxLeft = 7;
    constexpr int kBoxRight = 70;
    constexpr int kTextColumn = 10;
    constexpr int kRows[] = { 2, 4, 5, 6, 7, 9, 10, 11, 13, 14, 16, 17, 18, 19 };
    constexpr int kLineCount = static_cast<int>(sizeof(kRows) / sizeof(kRows[0]));

    // The original waits 40 seconds for a key before going on by itself.
    constexpr double kTimeout = 40.0;

    const Color kText{ 170, 170, 170, 255 }; // EGA light grey, as in DOS text mode
}

void WarningState::Init(const std::string& /*configfile*/)
{
}

void WarningState::Shutdown()
{
}

void WarningState::OnEnter()
{
    m_EnterTime = GetTime();
    // Drop the key press that brought us here.
    while (GetKeyPressed() != 0)
    {
    }
    m_Lines.clear();
    std::string status;
    if (LoadStarflightData(status))
        m_Lines = g_starflightData.OverlayStrings("GAME-OV", "I N T E R S T E L", kLineCount);

    // Without the text there's nothing to show.
    if (m_Lines.empty())
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
}

void WarningState::OnExit()
{
}

void WarningState::Update()
{
    if (GetKeyPressed() != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || GetTime() - m_EnterTime >= kTimeout)
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
}

void WarningState::Draw()
{
    ClearBackground(BLACK);
    if (m_Lines.empty())
        return;

    // A text cell wide enough for the widest line, and as tall as fits.
    float widest = 0.0f;
    size_t longest = 1;
    for (size_t i = 1; i < m_Lines.size(); ++i)
    {
        widest = std::max(widest, MeasureTextEx(*g_font, m_Lines[i].c_str(), g_fontDrawSize, 1).x);
        longest = std::max(longest, m_Lines[i].size());
    }
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    const int columns = kBoxRight - kBoxLeft + 1;
    const int rows = kBoxBottom - kBoxTop + 1;
    const float cellW = std::min(std::ceil(widest / static_cast<float>(longest)), std::floor(screenW / columns));
    const float cellH = std::floor(screenH / (rows + 2));
    const float left = std::floor((screenW - cellW * columns) * 0.5f);
    const float top = std::floor((screenH - cellH * rows) * 0.5f);

    // The double-line box.
    const Rectangle outer{ left + cellW * 0.5f - 2.0f, top + cellH * 0.5f - 2.0f,
                           cellW * (columns - 1) + 4.0f, cellH * (rows - 1) + 4.0f };
    DrawRectangleLinesEx(outer, 1.0f, kText);
    DrawRectangleLinesEx(Rectangle{ outer.x + 3.0f, outer.y + 3.0f, outer.width - 6.0f, outer.height - 6.0f }, 1.0f, kText);

    for (int i = 0; i < kLineCount; ++i)
    {
        const std::string& line = m_Lines[static_cast<size_t>(i)];
        const float y = top + cellH * (kRows[i] - kBoxTop) + std::floor((cellH - g_fontDrawSize) * 0.5f);
        float x = left + cellW * (kTextColumn - kBoxLeft);
        if (i == 0)
        {
            // The heading sits centred in the box.
            const float width = MeasureTextEx(*g_font, line.c_str(), g_fontDrawSize, 1).x;
            x = std::floor(left + (cellW * columns - width) * 0.5f);
        }
        DrawTextEx(*g_font, line.c_str(), Vector2{ x, y }, g_fontDrawSize, 1, i == 0 ? WHITE : kText);
    }
}
