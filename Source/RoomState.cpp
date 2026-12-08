#include "RoomState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"

#include <cmath>
#include <memory>

void RoomState::ReadInput()
{
    m_Input = Input{};
    auto pressed = [](int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); };
    m_Input.dx = (pressed(KEY_RIGHT) ? 1 : 0) - (pressed(KEY_LEFT) ? 1 : 0);
    m_Input.dy = (pressed(KEY_UP) ? 1 : 0) - (pressed(KEY_DOWN) ? 1 : 0);
    m_Input.escape = IsKeyPressed(KEY_ESCAPE);
    m_Input.quit = m_Input.dx != 0 || m_Input.escape || IsKeyPressed(KEY_BACKSPACE);
    for (int key = GetKeyPressed(); key != 0; key = GetKeyPressed())
    {
        m_Input.any = true;
        const bool arrow = key == KEY_LEFT || key == KEY_RIGHT || key == KEY_UP || key == KEY_DOWN;
        const bool function = key >= KEY_F1 && key <= KEY_F12;
        if (!arrow && !function && key != KEY_ESCAPE && key != KEY_BACKSPACE)
            m_Input.trigger = true;
    }
    m_Input.any = m_Input.any || m_Input.dx != 0 || m_Input.dy != 0;
}

bool RoomState::HandleGameMenu(bool menuAllowed)
{
    if (m_Menu.IsOpen())
    {
        const GameMenu::Result result = m_Menu.Update();
        if (result == GameMenu::Result::Loaded)
        {
            // A loaded game resumes on the concourse.
            Leave();
        }
        else if (result == GameMenu::Result::QuitToMenu)
        {
            g_gameInProgress = false;
            g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        }
        return true;
    }
    if (!menuAllowed)
        return false;
    if (IsKeyPressed(KEY_ESCAPE))
    {
        while (GetKeyPressed() != 0)
        {
        }
        m_Menu.Open();
        return true;
    }
    if (HandleQuickKeys(m_Notice))
    {
        Leave();
        return true;
    }
    if (IsKeyPressed(KEY_F5) || IsKeyPressed(KEY_F9))
        m_NoticeTime = GetTime();
    return false;
}

void RoomState::Leave()
{
    ClearSteps();
    g_StateMachine->MakeStateTransition(STATE_STARPORTSTATE);
}

void RoomState::Queue(Step step)
{
    m_Then.push_back(std::move(step));
}

void RoomState::ClearSteps()
{
    m_Steps.clear();
    m_Then.clear();
}

void RoomState::RunSteps()
{
    for (Step& step : m_Then)
        m_Steps.push_back(std::move(step));
    m_Then.clear();

    while (!m_Steps.empty())
    {
        Step step = m_Steps.front();
        if (!step())
        {
            for (auto it = m_Then.rbegin(); it != m_Then.rend(); ++it)
                m_Steps.insert(m_Steps.begin() + 1, std::move(*it));
            m_Then.clear();
            return;
        }
        if (m_Steps.empty())
        {
            // The step cleared the queue (it left the room).
            m_Then.clear();
            return;
        }
        m_Steps.pop_front();
        for (auto it = m_Then.rbegin(); it != m_Then.rend(); ++it)
            m_Steps.push_front(std::move(*it));
        m_Then.clear();
    }
}

void RoomState::QueueWaitKey()
{
    Queue([this]()
          {
              if (!m_Input.any)
                  return false;
              m_Input = Input{};
              return true;
          });
}

void RoomState::QueueWaitTrigger()
{
    Queue([this]()
          {
              if (!m_Input.trigger)
                  return false;
              m_Input = Input{};
              return true;
          });
}

void RoomState::QueueDelay(double seconds)
{
    auto end = std::make_shared<double>(-1.0);
    Queue([end, seconds]()
          {
              if (*end < 0.0)
                  *end = GetTime() + seconds;
              return GetTime() >= *end;
          });
}

void RoomState::QueueMessagePause(double seconds)
{
    auto end = std::make_shared<double>(-1.0);
    Queue([this, end, seconds]()
          {
              if (*end < 0.0)
                  *end = GetTime() + seconds;
              if (GetTime() >= *end || m_Input.any)
              {
                  m_Input = Input{};
                  return true;
              }
              return false;
          });
}

void RoomState::QueueTextEntry(int x, int top, int maxLength, bool digitsOnly, int color,
                               std::function<void(const std::string&)> done, char alsoAllowed)
{
    struct Entry
    {
        std::string text;
        std::string drawn;
        bool cursorDrawn = false;
        int cursorX = 0;
        bool started = false;
    };
    auto entry = std::make_shared<Entry>();
    Queue([this, entry, x, top, maxLength, digitsOnly, color, done, alsoAllowed]()
          {
              const Starflight::Font& small = Font(1);
              const int cursorColor = Ega(Colors::kBrown);
              auto undraw = [&]()
              {
                  if (entry->cursorDrawn)
                      m_Screen.Text(small, entry->cursorX, top, "#", cursorColor, true);
                  m_Screen.Text(small, x, top, entry->drawn, color, true);
                  entry->cursorDrawn = false;
                  entry->drawn.clear();
              };
              if (!entry->started)
              {
                  entry->started = true;
                  while (GetCharPressed() != 0)
                  {
                  }
              }
              else
              {
                  for (int c = GetCharPressed(); c != 0; c = GetCharPressed())
                  {
                      if (c >= 'a' && c <= 'z')
                          c -= 0x20;
                      const bool printable = c > 0x20 && c < 0x5B;
                      const bool space = c == ' ' && !entry->text.empty();
                      const bool allowed = digitsOnly ? ((c >= '0' && c <= '9') || (alsoAllowed && c == alsoAllowed))
                                                      : (printable || space);
                      if (allowed && static_cast<int>(entry->text.size()) < maxLength)
                          entry->text += static_cast<char>(c);
                  }
                  if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !entry->text.empty())
                      entry->text.pop_back();
              }
              const bool finished = (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) && !entry->text.empty();

              undraw();
              if (finished)
              {
                  // The typed text stays on the screen, as in the original.
                  m_Screen.Text(small, x, top, entry->text, color, true);
                  m_Input = Input{};
                  done(entry->text);
                  return true;
              }
              entry->drawn = entry->text;
              const int end = m_Screen.Text(small, x, top, entry->drawn, color, true);
              entry->cursorX = end;
              if (static_cast<int>(GetTime() * 2.0) % 2 == 0)
              {
                  m_Screen.Text(small, entry->cursorX, top, "#", cursorColor, true);
                  entry->cursorDrawn = true;
              }
              m_Input = Input{};
              return false;
          });
}

int RoomState::Ega(int named)
{
    return g_starflightData.EgaFromColorIndex(named);
}

const Starflight::Font& RoomState::Font(int number)
{
    return g_starflightArt.GetFont(number);
}

std::string RoomState::OverlayText(const char* overlay, int address)
{
    const uint8_t* length = g_starflightData.OverlayData(overlay, address + 2, 1);
    const uint8_t* chars = length ? g_starflightData.OverlayData(overlay, address + 3, *length) : nullptr;
    if (!chars)
        return "";
    return std::string(reinterpret_cast<const char*>(chars), *length);
}

void RoomState::MessageLine(int line, int length, const std::string& text, int color)
{
    m_Screen.Text(Font(1), 0x50 - length * 2, 0x17 - line * 6, text, color);
}

void RoomState::ClearMessageLine(int line, int color)
{
    const int y = 0x17 - line * 6;
    m_Screen.Fill(4, y - 4, 4 + 0x26 * 4, y, color);
}

void RoomState::DrawCursorBox(const uint8_t* table, int item, int color)
{
    if (!table || item < 0 || item > table[0])
        return;
    const uint8_t* entry = table + 1 + item * 4;
    m_Screen.XorBlock(entry[1], entry[0], entry[3], entry[2], color);
}

void RoomState::Trim(int x, int y, int type, int color, bool xorMode)
{
    const uint8_t* entry = g_starflightData.OverlayData("MISC-OV", 0xEFE5 + type * 4, 4);
    if (entry)
        m_Screen.Bitmap(entry + 2, entry[1], entry[0], x, y, color, xorMode);
}

void RoomState::SmallLogo(int x, int y, int color, bool xorMode)
{
    if (const uint8_t* logo = g_starflightData.ComData(0x52E1, 14))
        m_Screen.Bitmap(logo, 10, 10, x, y, color, xorMode);
}

std::string RoomState::RightAligned(int64_t value, int width)
{
    std::string text = std::to_string(value);
    if (static_cast<int>(text.size()) < width)
        text.insert(0, static_cast<size_t>(width) - text.size(), ' ');
    return text;
}

void RoomState::Draw()
{
    ClearBackground(BLACK);
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    if (!m_Ready)
    {
        DrawOutlinedText(g_font, m_Status, Vector2{ 8.0f, 40.0f }, g_fontDrawSize, 1, RED);
        DrawOutlinedText(g_smallFont, "ESC: back", Vector2{ 8.0f, screenH - 16.0f }, g_smallFontDrawSize, 1,
                         LIGHTGRAY);
        return;
    }

    // Placed as the concourse and the title picture are.
    const float top = std::floor((screenH - 200.0f) * 0.5f) - 10.0f;
    m_Screen.Draw(Vector2{ std::floor((screenW - 320.0f) * 0.5f), top });

    const std::string help = HelpText();
    if (!help.empty())
    {
        const float helpWidth = MeasureTextEx(*g_smallFont, help.c_str(), g_smallFontDrawSize, 1).x;
        DrawOutlinedText(g_smallFont, help, Vector2{ std::floor((screenW - helpWidth) * 0.5f), screenH - 12.0f },
                         g_smallFontDrawSize, 1, DARKGRAY);
    }
    if (!m_Notice.empty() && GetTime() - m_NoticeTime < 3.0)
    {
        const float width = MeasureTextEx(*g_font, m_Notice.c_str(), g_fontDrawSize, 1).x;
        DrawOutlinedText(g_font, m_Notice, Vector2{ std::floor((screenW - width) * 0.5f), top + 200.0f + 8.0f },
                         g_fontDrawSize, 1, Color{ 85, 255, 255, 255 });
    }
    m_Menu.Draw();
}
