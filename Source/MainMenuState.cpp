#include "MainMenuState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>

namespace
{
    constexpr float kItemHeight = 14.0f;
    constexpr int kVisibleSaves = 8;

    const Color kItem{ 170, 170, 170, 255 };
    const Color kSelected{ 255, 255, 85, 255 };   // EGA yellow
    const Color kMessage{ 85, 255, 255, 255 };    // EGA light cyan
    const Color kPanel{ 0, 0, 0, 200 };
    const Color kBorder{ 85, 85, 255, 255 };      // EGA light blue

    std::string SaveLabel(const Starflight::SaveInfo& save)
    {
        const std::time_t when = static_cast<std::time_t>(save.savedAt);
        char date[32];
        std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M", std::localtime(&when));
        std::string label = save.name + "   " + date;
        if (!save.summary.empty())
            label += "   " + save.summary;
        return label;
    }
}

void MainMenuState::Init(const std::string& /*configfile*/)
{
}

void MainMenuState::Shutdown()
{
    if (m_HasSplash)
        UnloadTexture(m_Splash);
    m_HasSplash = false;
}

void MainMenuState::OnEnter()
{
    while (GetKeyPressed() != 0)
    {
    }
    std::string status;
    if (!m_OptionsLoaded && LoadStarflightData(status))
    {
        LoadOptions();
        m_OptionsLoaded = true;
    }
    if (!m_HasSplash && LoadStarflightArt(status))
    {
        if (const Starflight::ArtItem* splash = g_starflightArt.Find("SPLASH"))
        {
            m_Splash = PictureToTexture(splash->picture);
            m_HasSplash = true;
        }
    }
    m_Message.clear();
    OpenPage(Page::Main);
}

void MainMenuState::OnExit()
{
}

std::vector<std::string> MainMenuState::Items() const
{
    switch (m_Page)
    {
    case Page::Main:
        return { "NEW GAME", "LOAD GAME", "OPTIONS", "QUIT" };
    case Page::Load:
    {
        std::vector<std::string> items;
        for (const Starflight::SaveInfo& save : m_Saves)
            items.push_back(SaveLabel(save));
        items.push_back("BACK");
        return items;
    }
    case Page::Options:
        return { std::string("AUTOSAVE ON TAKEOFF AND LANDING: ") + (g_autoSaveEnabled ? "ON" : "OFF"), "BACK" };
    }
    return {};
}

void MainMenuState::OpenPage(Page page)
{
    m_Page = page;
    m_Selected = 0;
    m_Scroll = 0;
    if (page == Page::Load)
    {
        m_Saves = Starflight::ListSaves(SavesFolder());
        if (m_Saves.empty())
            m_Message = "NO SAVED GAMES";
    }
}

void MainMenuState::Activate(int item)
{
    std::string status;
    switch (m_Page)
    {
    case Page::Main:
        if (item == 0)
        {
            // A new game starts at the starport, as the original does.
            if (StartNewGame(status))
            {
                m_Message.clear();
                g_StateMachine->MakeStateTransition(STATE_STARPORTSTATE);
            }
            else
                m_Message = status;
        }
        else if (item == 1)
        {
            m_Message.clear();
            OpenPage(Page::Load);
        }
        else if (item == 2)
        {
            m_Message.clear();
            OpenPage(Page::Options);
        }
        else
        {
            g_Engine->m_Done = true;
        }
        break;
    case Page::Load:
        if (item < static_cast<int>(m_Saves.size()))
        {
            const std::string file = std::filesystem::path(m_Saves[static_cast<size_t>(item)].path).filename().string();
            // The starport is the only place built so far, so every save resumes there.
            if (LoadGame(file, status))
            {
                m_Message.clear();
                g_StateMachine->MakeStateTransition(STATE_STARPORTSTATE);
            }
            else
                m_Message = status;
        }
        else
        {
            m_Message.clear();
            OpenPage(Page::Main);
            m_Selected = 1;
        }
        break;
    case Page::Options:
        if (item == 0)
        {
            g_autoSaveEnabled = !g_autoSaveEnabled;
            SaveOptions();
        }
        else
        {
            OpenPage(Page::Main);
            m_Selected = 2;
        }
        break;
    }
}

Rectangle MainMenuState::ItemRect(int item) const
{
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    const float width = m_Page == Page::Main ? 140.0f : 400.0f;
    const int shown = std::min(static_cast<int>(Items().size()), m_Page == Page::Load ? kVisibleSaves + 1 : 99);
    const float top = std::floor(screenH * 0.62f - shown * kItemHeight * 0.5f);
    return Rectangle{ std::floor((screenW - width) * 0.5f), top + (item - m_Scroll) * kItemHeight, width, kItemHeight };
}

void MainMenuState::Update()
{
    const int count = static_cast<int>(Items().size());

    if (IsKeyPressed(KEY_ESCAPE))
    {
        if (m_Page == Page::Main)
            g_StateMachine->MakeStateTransition(STATE_TITLESTATE);
        else
            Activate(count - 1); // BACK
        return;
    }
    if (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP))
        m_Selected = (m_Selected + count - 1) % count;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN))
        m_Selected = (m_Selected + 1) % count;
    if (m_Page == Page::Options && m_Selected == 0 && (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT)))
        Activate(0);

    // Mouse: hover selects, a click chooses.
    Vector2 mouse = GetMousePosition();
    const float inputScale = g_Engine->GetInputScale();
    if (inputScale > 0.0f)
    {
        mouse.x /= inputScale;
        mouse.y /= inputScale;
    }
    const Vector2 delta = GetMouseDelta();
    for (int i = m_Scroll; i < count; ++i)
    {
        if (!CheckCollisionPointRec(mouse, ItemRect(i)))
            continue;
        if (delta.x != 0.0f || delta.y != 0.0f)
            m_Selected = i;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            m_Selected = i;
            Activate(i);
            return;
        }
    }

    // Keep the selection on screen in the save list.
    if (m_Page == Page::Load)
    {
        if (m_Selected < m_Scroll)
            m_Scroll = m_Selected;
        if (m_Selected > m_Scroll + kVisibleSaves)
            m_Scroll = m_Selected - kVisibleSaves;
    }

    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))
        Activate(m_Selected);
}

void MainMenuState::Draw()
{
    ClearBackground(BLACK);
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);

    // The title picture, dimmed, behind the menu.
    if (m_HasSplash)
    {
        const Rectangle dest{ std::floor((screenW - 320.0f) * 0.5f), std::floor((screenH - 200.0f) * 0.5f) - 10.0f,
                              320.0f, 200.0f };
        DrawTexturePro(m_Splash, Rectangle{ 0, 0, static_cast<float>(m_Splash.width), static_cast<float>(m_Splash.height) },
                       dest, Vector2{ 0, 0 }, 0.0f, Color{ 110, 110, 110, 255 });
    }

    const std::vector<std::string> items = Items();
    const int count = static_cast<int>(items.size());
    const int shown = m_Page == Page::Load ? std::min(count, kVisibleSaves + 1) : count;
    if (shown > 0)
    {
        const Rectangle first = ItemRect(m_Scroll);
        const Rectangle panel{ first.x - 8.0f, first.y - 6.0f, first.width + 16.0f, shown * kItemHeight + 12.0f };
        DrawRectangleRec(panel, kPanel);
        DrawRectangleLinesEx(panel, 1.0f, kBorder);
    }
    for (int i = m_Scroll; i < m_Scroll + shown && i < count; ++i)
    {
        const Rectangle rect = ItemRect(i);
        const std::string& text = items[static_cast<size_t>(i)];
        const float width = MeasureTextEx(*g_font, text.c_str(), g_fontDrawSize, 1).x;
        const float x = m_Page == Page::Main ? std::floor(rect.x + (rect.width - width) * 0.5f) : rect.x + 10.0f;
        const float y = rect.y + std::floor((kItemHeight - g_fontDrawSize) * 0.5f);
        const bool selected = i == m_Selected;
        if (selected)
            DrawTextEx(*g_font, ">", Vector2{ x - 9.0f, y }, g_fontDrawSize, 1, kSelected);
        DrawTextEx(*g_font, text.c_str(), Vector2{ x, y }, g_fontDrawSize, 1, selected ? kSelected : kItem);
    }

    if (!m_Message.empty())
    {
        const float width = MeasureTextEx(*g_font, m_Message.c_str(), g_fontDrawSize, 1).x;
        DrawOutlinedText(g_font, m_Message, Vector2{ std::floor((screenW - width) * 0.5f), screenH - 22.0f },
                         g_fontDrawSize, 1, kMessage);
    }
}
