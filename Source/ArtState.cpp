#include "ArtState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cstdio>

namespace
{
    constexpr float kListX = 8.0f;
    constexpr float kListY = 24.0f;
    constexpr float kListWidth = 140.0f;
    constexpr float kFooterHeight = 16.0f;

    const Color kPanelFill{ 12, 16, 32, 230 };
    const Color kPanelBorder{ 60, 80, 120, 255 };
    const Color kHighlight{ 40, 70, 120, 255 };
    const Color kText{ 180, 190, 200, 255 };
    const Color kGroup{ 120, 160, 210, 255 };
    const Color kTitle{ 180, 220, 255, 255 };
    const Color kEmpty{ 28, 0, 28, 255 }; // behind pixels the picture leaves empty

    float LineHeight()
    {
        return g_smallFontDrawSize + 2.0f;
    }

    void DrawPanel(float x, float y, float w, float h)
    {
        DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), kPanelFill);
        DrawRectangleLines(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), kPanelBorder);
    }
}

void ArtState::Init(const std::string& /*configfile*/)
{
}

void ArtState::Shutdown()
{
    ReleaseTexture();
}

void ArtState::OnEnter()
{
    m_Loaded = LoadStarflightArt(m_Status);
}

void ArtState::OnExit()
{
    ReleaseTexture();
}

void ArtState::ReleaseTexture()
{
    if (m_TextureIndex >= 0)
        UnloadTexture(m_Texture);
    m_TextureIndex = -1;
}

int ArtState::VisibleRows() const
{
    const float height = static_cast<float>(g_Engine->m_RenderHeight) - kListY - kFooterHeight - 4.0f;
    return std::max(1, static_cast<int>(height / LineHeight()));
}

void ArtState::Select(int index)
{
    const int count = static_cast<int>(g_starflightArt.Items().size());
    if (count == 0)
        return;
    m_Selected = std::clamp(index, 0, count - 1);
    const int visible = VisibleRows();
    if (m_Selected < m_Scroll)
        m_Scroll = m_Selected;
    if (m_Selected >= m_Scroll + visible)
        m_Scroll = m_Selected - visible + 1;
}

void ArtState::Update()
{
    if (IsKeyPressed(KEY_ESCAPE))
    {
        g_StateMachine->MakeStateTransition(STATE_TITLESTATE);
        return;
    }
    if (!m_Loaded)
        return;

    int target = m_Selected;
    if (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP))
        target -= 1;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN))
        target += 1;
    if (IsKeyPressed(KEY_PAGE_UP))
        target -= VisibleRows();
    if (IsKeyPressed(KEY_PAGE_DOWN))
        target += VisibleRows();
    if (IsKeyPressed(KEY_HOME))
        target = 0;
    if (IsKeyPressed(KEY_END))
        target = static_cast<int>(g_starflightArt.Items().size()) - 1;
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f)
        target += (wheel > 0.0f) ? -1 : 1;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        Vector2 mouse = GetMousePosition();
        const float inputScale = g_Engine->GetInputScale();
        if (inputScale > 0.0f)
        {
            mouse.x /= inputScale;
            mouse.y /= inputScale;
        }
        if (mouse.x >= kListX && mouse.x < kListX + kListWidth && mouse.y >= kListY)
            target = m_Scroll + static_cast<int>((mouse.y - kListY) / LineHeight());
    }

    if (target != m_Selected)
        Select(target);
}

void ArtState::Draw()
{
    ClearBackground(Color{ 8, 10, 20, 255 });

    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    const float lineH = LineHeight();

    DrawOutlinedText(g_font, "ORIGINAL ART", Vector2{ 8.0f, 6.0f }, g_fontDrawSize, 1, kTitle);
    if (!m_Loaded)
    {
        DrawOutlinedText(g_smallFont, m_Status, Vector2{ 8.0f, 40.0f }, g_smallFontDrawSize, 1, RED);
        DrawOutlinedText(g_smallFont, "ESC: return to title", Vector2{ 8.0f, screenH - kFooterHeight }, g_smallFontDrawSize, 1, LIGHTGRAY);
        return;
    }

    const auto& items = g_starflightArt.Items();
    const int visible = VisibleRows();

    // The list, with each group's name on its first item.
    DrawPanel(kListX, kListY - 2.0f, kListWidth, lineH * static_cast<float>(visible) + 4.0f);
    BeginScissorMode(static_cast<int>(kListX), static_cast<int>(kListY - 2.0f), static_cast<int>(kListWidth),
                     static_cast<int>(lineH * static_cast<float>(visible) + 4.0f));
    for (int i = 0; i < visible; ++i)
    {
        const int index = m_Scroll + i;
        if (index >= static_cast<int>(items.size()))
            break;
        const float y = kListY + lineH * static_cast<float>(i);
        if (index == m_Selected)
            DrawRectangle(static_cast<int>(kListX + 1), static_cast<int>(y), static_cast<int>(kListWidth - 2), static_cast<int>(lineH), kHighlight);
        const bool newGroup = index == 0 || items[static_cast<size_t>(index - 1)].group != items[static_cast<size_t>(index)].group;
        const std::string label = newGroup ? items[static_cast<size_t>(index)].group : "";
        DrawOutlinedText(g_smallFont, label, Vector2{ kListX + 4.0f, y }, g_smallFontDrawSize, 1, kGroup);
        DrawOutlinedText(g_smallFont, items[static_cast<size_t>(index)].name, Vector2{ kListX + 62.0f, y },
                         g_smallFontDrawSize, 1, index == m_Selected ? WHITE : kText);
    }
    EndScissorMode();

    // The selected picture, as large as fits, each pixel twice as wide as tall.
    const Starflight::ArtItem& item = items[static_cast<size_t>(m_Selected)];
    const Starflight::Picture& picture = item.picture;
    if (m_TextureIndex != m_Selected)
    {
        ReleaseTexture();
        m_Texture = PictureToTexture(picture);
        m_TextureIndex = m_Selected;
    }

    const float areaX = kListX + kListWidth + 8.0f;
    const float areaY = kListY + lineH + 2.0f;
    const float areaW = screenW - areaX - 8.0f;
    const float areaH = screenH - areaY - kFooterHeight - 4.0f;
    const float scale = std::min(areaW / (picture.width * 2.0f), areaH / static_cast<float>(picture.height));
    const float drawW = picture.width * 2.0f * scale;
    const float drawH = picture.height * scale;
    const Rectangle dest{ areaX + (areaW - drawW) * 0.5f, areaY + (areaH - drawH) * 0.5f, drawW, drawH };
    DrawRectangleRec(dest, kEmpty);
    DrawTexturePro(m_Texture, Rectangle{ 0, 0, static_cast<float>(picture.width), static_cast<float>(picture.height) },
                   dest, Vector2{ 0, 0 }, 0.0f, WHITE);

    char info[96];
    std::snprintf(info, sizeof(info), "%s   %d x %d", item.name.c_str(), picture.width, picture.height);
    DrawOutlinedText(g_smallFont, info, Vector2{ areaX, kListY }, g_smallFontDrawSize, 1, WHITE);

    DrawOutlinedText(g_smallFont, "Up/Down: select   Page Up/Down, Home/End   ESC: title",
                     Vector2{ 8.0f, screenH - kFooterHeight + 2.0f }, g_smallFontDrawSize, 1, LIGHTGRAY);
}
