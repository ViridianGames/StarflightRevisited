#include "GameMenu.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>

namespace
{
    constexpr float kItemHeight = 13.0f;
    constexpr int kMaxVisible = 10;
    constexpr int kMaxSlots = 99;

    const Color kItem{ 170, 170, 170, 255 };
    const Color kSelected{ 255, 255, 85, 255 };
    const Color kTitle{ 255, 255, 255, 255 };
    const Color kMessage{ 85, 255, 255, 255 };
    const Color kPanel{ 0, 0, 0, 230 };
    const Color kBorder{ 85, 85, 255, 255 };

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

    std::string FileName(const Starflight::SaveInfo& save)
    {
        return std::filesystem::path(save.path).filename().string();
    }

    // The lowest slot number not in use.
    int FreeSlot()
    {
        namespace fs = std::filesystem;
        for (int slot = 1; slot <= kMaxSlots; ++slot)
        {
            if (!fs::exists(fs::path(SavesFolder()) / Starflight::SlotSaveFile(slot)))
                return slot;
        }
        return kMaxSlots;
    }

    const char* PageTitle(int page)
    {
        static const char* titles[] = { "GAME OPTIONS", "SAVE GAME", "LOAD GAME", "OPTIONS" };
        return titles[page];
    }
}

void GameMenu::Open()
{
    m_Open = true;
    m_Message.clear();
    OpenPage(Page::Main);
}

void GameMenu::OpenPage(Page page)
{
    m_Page = page;
    m_Selected = 0;
    m_Scroll = 0;
    if (page == Page::Save || page == Page::Load)
    {
        m_Saves = Starflight::ListSaves(SavesFolder());
        if (page == Page::Save)
        {
            // Only manual saves can be overwritten from here.
            m_Saves.erase(std::remove_if(m_Saves.begin(), m_Saves.end(),
                                         [](const Starflight::SaveInfo& s) { return s.kind != Starflight::SaveKind::Manual; }),
                          m_Saves.end());
        }
        else if (m_Saves.empty())
        {
            m_Message = "NO SAVED GAMES";
        }
    }
}

std::vector<std::string> GameMenu::Items() const
{
    std::vector<std::string> items;
    switch (m_Page)
    {
    case Page::Main:
        return { "RESUME GAME", "SAVE GAME", "LOAD GAME", "OPTIONS", "QUIT TO MAIN MENU" };
    case Page::Save:
        items.push_back("NEW SAVE");
        for (const Starflight::SaveInfo& save : m_Saves)
            items.push_back("OVERWRITE  " + SaveLabel(save));
        break;
    case Page::Load:
        for (const Starflight::SaveInfo& save : m_Saves)
            items.push_back(SaveLabel(save));
        break;
    case Page::Options:
        items.push_back(std::string("AUTOSAVE ON TAKEOFF AND LANDING: ") + (g_autoSaveEnabled ? "ON" : "OFF"));
        break;
    }
    items.push_back("BACK");
    return items;
}

GameMenu::Result GameMenu::Activate(int item)
{
    const int count = static_cast<int>(Items().size());
    std::string status;
    switch (m_Page)
    {
    case Page::Main:
        if (item == 0)
        {
            m_Open = false;
            return Result::Resumed;
        }
        if (item == 1)
        {
            m_Message.clear();
            OpenPage(Page::Save);
        }
        else if (item == 2)
        {
            m_Message.clear();
            OpenPage(Page::Load);
        }
        else if (item == 3)
        {
            m_Message.clear();
            OpenPage(Page::Options);
        }
        else
        {
            m_Open = false;
            return Result::QuitToMenu;
        }
        return Result::None;

    case Page::Save:
        if (item == count - 1)
            break;
        {
            std::string file;
            std::string name;
            if (item == 0)
            {
                const int slot = FreeSlot();
                file = Starflight::SlotSaveFile(slot);
                name = "Save " + std::to_string(slot);
            }
            else
            {
                const Starflight::SaveInfo& save = m_Saves[static_cast<size_t>(item - 1)];
                file = FileName(save);
                name = save.name;
            }
            m_Message = SaveGame(file, Starflight::SaveKind::Manual, name, status) ? "GAME SAVED: " + name : status;
            OpenPage(Page::Main);
            return Result::None;
        }

    case Page::Load:
        if (item == count - 1)
            break;
        {
            const Starflight::SaveInfo& save = m_Saves[static_cast<size_t>(item)];
            if (LoadGame(FileName(save), status))
            {
                m_Open = false;
                return Result::Loaded;
            }
            m_Message = status;
            return Result::None;
        }

    case Page::Options:
        if (item == count - 1)
            break;
        g_autoSaveEnabled = !g_autoSaveEnabled;
        SaveOptions();
        return Result::None;
    }

    // BACK
    const Page from = m_Page;
    OpenPage(Page::Main);
    m_Selected = from == Page::Save ? 1 : from == Page::Load ? 2 : 3;
    return Result::None;
}

int GameMenu::VisibleItems() const
{
    return std::min(static_cast<int>(Items().size()), kMaxVisible);
}

Rectangle GameMenu::ItemRect(int item) const
{
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    const float width = m_Page == Page::Main || m_Page == Page::Options ? 260.0f : 440.0f;
    const float height = (VisibleItems() + 2) * kItemHeight;
    const float top = std::floor((screenH - height) * 0.5f) + 2.0f * kItemHeight;
    return Rectangle{ std::floor((screenW - width) * 0.5f), top + (item - m_Scroll) * kItemHeight, width, kItemHeight };
}

GameMenu::Result GameMenu::Update()
{
    if (!m_Open)
        return Result::None;
    const int count = static_cast<int>(Items().size());

    if (IsKeyPressed(KEY_ESCAPE))
    {
        if (m_Page == Page::Main)
        {
            m_Open = false;
            return Result::Resumed;
        }
        return Activate(count - 1); // BACK
    }
    if (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP))
        m_Selected = (m_Selected + count - 1) % count;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN))
        m_Selected = (m_Selected + 1) % count;
    if (m_Page == Page::Options && m_Selected == 0 && (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT)))
        return Activate(0);

    const int visible = VisibleItems();
    if (m_Selected < m_Scroll)
        m_Scroll = m_Selected;
    if (m_Selected >= m_Scroll + visible)
        m_Scroll = m_Selected - visible + 1;

    Vector2 mouse = GetMousePosition();
    const float inputScale = g_Engine->GetInputScale();
    if (inputScale > 0.0f)
    {
        mouse.x /= inputScale;
        mouse.y /= inputScale;
    }
    const Vector2 delta = GetMouseDelta();
    for (int i = m_Scroll; i < m_Scroll + visible && i < count; ++i)
    {
        if (!CheckCollisionPointRec(mouse, ItemRect(i)))
            continue;
        if (delta.x != 0.0f || delta.y != 0.0f)
            m_Selected = i;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            m_Selected = i;
            return Activate(i);
        }
    }

    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))
        return Activate(m_Selected);
    return Result::None;
}

void GameMenu::Draw() const
{
    if (!m_Open)
        return;
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    DrawRectangle(0, 0, static_cast<int>(screenW), static_cast<int>(screenH), Color{ 0, 0, 0, 120 });

    const std::vector<std::string> items = Items();
    const int count = static_cast<int>(items.size());
    const int visible = VisibleItems();
    const Rectangle first = ItemRect(m_Scroll);
    const Rectangle panel{ first.x - 10.0f, first.y - 2.0f * kItemHeight - 4.0f, first.width + 20.0f,
                           (visible + 2) * kItemHeight + 8.0f };
    DrawRectangleRec(panel, kPanel);
    DrawRectangleLinesEx(panel, 1.0f, kBorder);

    const char* title = PageTitle(static_cast<int>(m_Page));
    const float titleWidth = MeasureTextEx(*g_font, title, g_fontDrawSize, 1).x;
    DrawTextEx(*g_font, title, Vector2{ std::floor(panel.x + (panel.width - titleWidth) * 0.5f), panel.y + 6.0f },
               g_fontDrawSize, 1, kTitle);

    for (int i = m_Scroll; i < m_Scroll + visible && i < count; ++i)
    {
        const Rectangle rect = ItemRect(i);
        const float y = rect.y + std::floor((kItemHeight - g_fontDrawSize) * 0.5f);
        const bool selected = i == m_Selected;
        if (selected)
            DrawTextEx(*g_font, ">", Vector2{ rect.x, y }, g_fontDrawSize, 1, kSelected);
        DrawTextEx(*g_font, items[static_cast<size_t>(i)].c_str(), Vector2{ rect.x + 9.0f, y }, g_fontDrawSize, 1,
                   selected ? kSelected : kItem);
    }

    if (!m_Message.empty())
    {
        const float width = MeasureTextEx(*g_font, m_Message.c_str(), g_fontDrawSize, 1).x;
        DrawOutlinedText(g_font, m_Message, Vector2{ std::floor((screenW - width) * 0.5f), panel.y + panel.height + 6.0f },
                         g_fontDrawSize, 1, kMessage);
    }
}

bool HandleQuickKeys(std::string& message)
{
    std::string status;
    if (IsKeyPressed(KEY_F5))
        message = QuickSave(status) ? "QUICK SAVED" : status;
    if (IsKeyPressed(KEY_F9))
    {
        if (QuickLoad(status))
        {
            message = "QUICK LOADED";
            return true;
        }
        message = status;
    }
    return false;
}
