#include "PlanetScanState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

namespace
{
    constexpr int kListVisible = 16;
    constexpr float kListWidth = 200.0f;
    constexpr float kLegendWidth = 12.0f;
    constexpr float kLegendGap = 4.0f;
    constexpr float kPanelPad = 8.0f;
    constexpr const char* kDataPaths[] = {
        "Data/starflight",
        "Redist/Data/starflight",
        "../Redist/Data/starflight",
        "/mnt/ddrive/HeroicLibrary/Starflight/STARFLT/START",
    };

    void DrawPanel(float x, float y, float w, float h, Color fill, Color border)
    {
        DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), fill);
        DrawRectangleLines(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), border);
    }

    Color MakeColor(uint8_t r, uint8_t g, uint8_t b)
    {
        return Color{ r, g, b, 255 };
    }

    // Integer scale so the full 48×24 mercator + legend fits in the free area.
    int ComputeMapPixelScale(float screenW, float screenH, float mapOriginX, float mapOriginY)
    {
        const float legendBlock = kLegendWidth + kLegendGap + kPanelPad;
        const float availW = screenW - mapOriginX - legendBlock - 4.0f;
        // Leave room for LAT/LONG header, info lines, footer
        const float availH = screenH - mapOriginY - 72.0f;

        const int scaleW = std::max(1, static_cast<int>(availW / Starflight::kMercatorWidth));
        const int scaleH = std::max(1, static_cast<int>(availH / Starflight::kMercatorHeight));
        // Prefer 5–6 on 640×360; never exceed what fits
        return std::clamp(std::min(scaleW, scaleH), 1, 6);
    }
}

void PlanetScanState::Init(const std::string& /*configfile*/)
{
}

void PlanetScanState::Shutdown()
{
    UnloadMapTexture();
}

void PlanetScanState::OnEnter()
{
    m_status.clear();
    if (!EnsureDataLoaded())
        return;

    // Prefer the user's reference planet (125,100 orbit 1) if present.
    const auto& planets = m_archive.Planets();
    for (size_t i = 0; i < planets.size(); ++i)
    {
        if (planets[i].x == 125 && planets[i].y == 100 && planets[i].orbit == 1)
        {
            m_selected = static_cast<int>(i);
            break;
        }
    }

    if (!planets.empty())
        SelectPlanet(m_selected);
}

void PlanetScanState::OnExit()
{
    UnloadMapTexture();
}

bool PlanetScanState::EnsureDataLoaded()
{
    if (m_dataLoaded)
        return true;

    for (const char* path : kDataPaths)
    {
        if (!fs::exists(fs::path(path) / "STARA.COM") || !fs::exists(fs::path(path) / "STARB.COM"))
            continue;

        if (m_archive.LoadFromDirectory(path))
        {
            m_dataLoaded = true;
            m_status = std::string("Loaded ") + path
                + "  (" + std::to_string(m_archive.Planets().size()) + " planets, "
                + std::to_string(m_archive.ColorMaps().size()) + " cmaps)";
            m_listScroll = 0;
            return true;
        }
        m_status = m_archive.LastError();
    }

    m_status = "Could not load STARA.COM / STARB.COM (try Data/starflight/)";
    return false;
}

void PlanetScanState::UnloadMapTexture()
{
    if (m_hasTexture)
    {
        UnloadTexture(m_mapTexture);
        m_mapTexture = {};
        m_hasTexture = false;
    }
}

Color PlanetScanState::HeightToTerrainColor(int8_t height) const
{
    // Fallback if no CMAP — should not be used once data is loaded.
    if (height < 0)
        return MakeColor(0x00, 0x00, 0xAA);
    const int t = std::clamp(static_cast<int>(height), 0, 127);
    return MakeColor(static_cast<uint8_t>(0x40 + t), static_cast<uint8_t>(0x30 + t / 2), 0x10);
}

Color PlanetScanState::HeightToScanColor(int8_t height, int species) const
{
    if (m_viewMode == ViewMode::Height)
    {
        const unsigned char g = static_cast<unsigned char>(std::clamp(static_cast<int>(height) + 128, 0, 255));
        return MakeColor(g, g, g);
    }

    const uint8_t* palette = m_archive.ColorMapForSpecies(species);
    if (!palette)
        return HeightToTerrainColor(height);

    const int ega = Starflight::DataArchive::HeightToEgaIndex(height, palette);
    uint8_t r, g, b;
    Starflight::DataArchive::EgaIndexToRgb(ega, r, g, b);
    return MakeColor(r, g, b);
}

void PlanetScanState::RebuildMapTexture()
{
    UnloadMapTexture();
    if (m_heightMap.size() < static_cast<size_t>(Starflight::kMercatorWidth * Starflight::kMercatorHeight))
        return;

    int species = 0;
    const auto& planets = m_archive.Planets();
    if (!planets.empty() && m_selected >= 0 && m_selected < static_cast<int>(planets.size()))
        species = planets[static_cast<size_t>(m_selected)].species;

    Image img = GenImageColor(Starflight::kMercatorWidth, Starflight::kMercatorHeight, BLACK);
    for (int y = 0; y < Starflight::kMercatorHeight; ++y)
    {
        for (int x = 0; x < Starflight::kMercatorWidth; ++x)
        {
            const int8_t h = m_heightMap[static_cast<size_t>(y * Starflight::kMercatorWidth + x)];
            const Color c = HeightToScanColor(h, species);
            // Original extractplanets draws y=23 at the top of the image.
            ImageDrawPixel(&img, x, Starflight::kMercatorHeight - 1 - y, c);
        }
    }

    m_mapTexture = LoadTextureFromImage(img);
    SetTextureFilter(m_mapTexture, TEXTURE_FILTER_POINT);
    UnloadImage(img);
    m_hasTexture = true;
}

void PlanetScanState::SelectPlanet(int index)
{
    const auto& planets = m_archive.Planets();
    if (planets.empty())
        return;

    m_selected = std::clamp(index, 0, static_cast<int>(planets.size()) - 1);

    if (m_selected < m_listScroll)
        m_listScroll = m_selected;
    if (m_selected >= m_listScroll + kListVisible)
        m_listScroll = m_selected - kListVisible + 1;

    const auto& p = planets[static_cast<size_t>(m_selected)];
    m_heightMap = m_generator.GenerateMercator(p.seed);
    if (p.species == 18)
        m_generator.ApplyEarthMap(m_heightMap, m_archive.EarthMap());

    RebuildMapTexture();

    char buf[160];
    const int cmapRow = m_archive.SelectColorMapRow(p.species);
    std::snprintf(buf, sizeof(buf), "Planet %d / %zu  seed 0x%04X  CMAP row %d",
                  m_selected + 1, planets.size(), p.seed, cmapRow);
    m_status = buf;
}

void PlanetScanState::Update()
{
    if (IsKeyPressed(KEY_ESCAPE))
    {
        g_StateMachine->MakeStateTransition(STATE_TITLESTATE);
        return;
    }

    if (!m_dataLoaded)
    {
        if (IsKeyPressed(KEY_R))
            EnsureDataLoaded();
        return;
    }

    const auto& planets = m_archive.Planets();
    if (planets.empty())
        return;

    int delta = 0;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || IsKeyPressedRepeat(KEY_UP))
        delta = -1;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) || IsKeyPressedRepeat(KEY_DOWN))
        delta = 1;
    if (IsKeyPressed(KEY_PAGE_UP) || IsKeyPressedRepeat(KEY_PAGE_UP))
        delta = -kListVisible;
    if (IsKeyPressed(KEY_PAGE_DOWN) || IsKeyPressedRepeat(KEY_PAGE_DOWN))
        delta = kListVisible;
    if (IsKeyPressed(KEY_HOME))
        delta = -m_selected;
    if (IsKeyPressed(KEY_END))
        delta = static_cast<int>(planets.size()) - 1 - m_selected;

    // Jump to Earth
    if (IsKeyPressed(KEY_E))
    {
        for (size_t i = 0; i < planets.size(); ++i)
        {
            if (planets[i].species == 18)
            {
                SelectPlanet(static_cast<int>(i));
                return;
            }
        }
    }

    // Jump to reference planet 125,100 orbit 1 (screenshot)
    if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1))
    {
        for (size_t i = 0; i < planets.size(); ++i)
        {
            if (planets[i].x == 125 && planets[i].y == 100 && planets[i].orbit == 1)
            {
                SelectPlanet(static_cast<int>(i));
                return;
            }
        }
    }

    if (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_V))
    {
        m_viewMode = (m_viewMode == ViewMode::Height) ? ViewMode::Terrain : ViewMode::Height;
        RebuildMapTexture();
    }

    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f)
        delta = (wheel > 0.0f) ? -3 : 3;

    if (delta != 0)
        SelectPlanet(m_selected + delta);

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        Vector2 mouse = GetMousePosition();
        const float inputScale = g_Engine->GetInputScale();
        if (inputScale > 0.0f)
        {
            mouse.x /= inputScale;
            mouse.y /= inputScale;
        }
        const float listX = 8.0f;
        const float listY = 28.0f;
        const float lineH = g_smallFontDrawSize + 2.0f;
        const float listW = kListWidth;
        if (mouse.x >= listX && mouse.x < listX + listW && mouse.y >= listY)
        {
            const int row = static_cast<int>((mouse.y - listY) / lineH);
            if (row >= 0 && row < kListVisible)
                SelectPlanet(m_listScroll + row);
        }
    }
}

void PlanetScanState::DrawLegendBar(float x, float y, float w, float h, int species) const
{
    // Original UI shows a vertical strip of the elevation color scale (high → low).
    const uint8_t* palette = m_archive.ColorMapForSpecies(species);
    // Height bands used by the game: 0, 8, 16, 24, 32, 40, 48, 56
    // Represent high elevations at top (white/grey) and low/ocean at bottom (blue).
    const int slots[8] = { 56, 48, 40, 32, 24, 16, 8, 0 };
    const float bandH = h / 8.0f;

    DrawRectangleLines(static_cast<int>(x) - 1, static_cast<int>(y) - 1,
                       static_cast<int>(w) + 2, static_cast<int>(h) + 2, Color{ 100, 140, 200, 255 });

    for (int i = 0; i < 8; ++i)
    {
        Color c;
        if (palette && m_viewMode == ViewMode::Terrain)
        {
            // Sample a representative height that maps to this slot
            // slot = (h>>1)&0x38  =>  h in [slot*2, slot*2+1] for positive; 0 for ocean
            const int slot = slots[i];
            int8_t sampleH = 0;
            if (slot == 0)
                sampleH = -1; // negative → ocean/low band
            else
                sampleH = static_cast<int8_t>(std::min(127, slot * 2));

            const int ega = Starflight::DataArchive::HeightToEgaIndex(sampleH, palette);
            uint8_t r, g, b;
            Starflight::DataArchive::EgaIndexToRgb(ega, r, g, b);
            c = MakeColor(r, g, b);
        }
        else
        {
            const int g = (7 - i) * 32;
            c = MakeColor(static_cast<uint8_t>(g), static_cast<uint8_t>(g), static_cast<uint8_t>(g));
        }

        DrawRectangle(static_cast<int>(x), static_cast<int>(y + bandH * static_cast<float>(i)),
                      static_cast<int>(w), static_cast<int>(bandH) + 1, c);
    }
}

void PlanetScanState::Draw()
{
    ClearBackground(Color{ 8, 10, 20, 255 });

    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);

    DrawOutlinedText(g_font, "MERCATOR PLANET SCAN", Vector2{ 8.0f, 6.0f }, g_fontDrawSize, 1,
                     Color{ 180, 220, 255, 255 });

    if (!m_dataLoaded)
    {
        DrawOutlinedText(g_smallFont, m_status, Vector2{ 8.0f, 40.0f }, g_smallFontDrawSize, 1, RED);
        DrawOutlinedText(g_smallFont, "Press R to retry  |  ESC return to title",
                         Vector2{ 8.0f, screenH - 16.0f }, g_smallFontDrawSize, 1, LIGHTGRAY);
        return;
    }

    const auto& planets = m_archive.Planets();
    const auto& types = m_archive.PlanetTypes();

    // --- Planet list ---
    const float listX = 8.0f;
    const float listY = 28.0f;
    const float listW = kListWidth;
    const float lineH = g_smallFontDrawSize + 2.0f;
    const float listH = lineH * static_cast<float>(kListVisible) + 4.0f;
    DrawPanel(listX, listY - 2.0f, listW, listH, Color{ 12, 16, 32, 230 }, Color{ 60, 80, 120, 255 });

    for (int i = 0; i < kListVisible; ++i)
    {
        const int idx = m_listScroll + i;
        if (idx < 0 || idx >= static_cast<int>(planets.size()))
            break;

        const auto& p = planets[static_cast<size_t>(idx)];
        char line[64];
        std::snprintf(line, sizeof(line), "%3d,%3d o%d sp%02d", p.x, p.y, p.orbit, p.species);

        const float y = listY + lineH * static_cast<float>(i);
        if (idx == m_selected)
            DrawRectangle(static_cast<int>(listX + 1), static_cast<int>(y), static_cast<int>(listW - 2),
                          static_cast<int>(lineH), Color{ 40, 70, 120, 255 });

        DrawOutlinedText(g_smallFont, line, Vector2{ listX + 4.0f, y }, g_smallFontDrawSize, 1,
                         idx == m_selected ? WHITE : Color{ 180, 190, 200, 255 });
    }

    // --- Mercator scan + legend (scaled to fit remaining width/height) ---
    const float mapX = listX + listW + 12.0f;
    const float mapY = 36.0f;
    const int mapScale = ComputeMapPixelScale(screenW, screenH, mapX, mapY);
    const float mapW = static_cast<float>(Starflight::kMercatorWidth * mapScale);
    const float mapH = static_cast<float>(Starflight::kMercatorHeight * mapScale);
    const float legendW = kLegendWidth;
    const float legendGap = kLegendGap;

    DrawPanel(mapX - 4.0f, mapY - 14.0f, mapW + legendW + legendGap + 12.0f, mapH + 28.0f,
              Color{ 40, 40, 48, 255 }, Color{ 80, 100, 160, 255 });

    DrawOutlinedText(g_smallFont, "LAT", Vector2{ mapX + mapW * 0.25f, mapY - 12.0f },
                     g_smallFontDrawSize, 1, Color{ 20, 20, 20, 255 });
    DrawOutlinedText(g_smallFont, "LONG", Vector2{ mapX + mapW * 0.55f, mapY - 12.0f },
                     g_smallFontDrawSize, 1, Color{ 20, 20, 20, 255 });

    DrawPanel(mapX - 2.0f, mapY - 2.0f, mapW + 4.0f, mapH + 4.0f,
              Color{ 0, 0, 0, 255 }, Color{ 0, 0, 0, 255 });

    if (m_hasTexture)
    {
        const Rectangle src{ 0, 0, static_cast<float>(m_mapTexture.width), static_cast<float>(m_mapTexture.height) };
        const Rectangle dst{ mapX, mapY, mapW, mapH };
        DrawTexturePro(m_mapTexture, src, dst, Vector2{ 0, 0 }, 0.0f, WHITE);
    }

    int species = 0;
    if (!planets.empty())
        species = planets[static_cast<size_t>(m_selected)].species;
    DrawLegendBar(mapX + mapW + legendGap, mapY, legendW, mapH, species);

    const char* modeLabel = (m_viewMode == ViewMode::Height) ? "HEIGHT" : "EGA/CMAP";
    DrawOutlinedText(g_smallFont, modeLabel, Vector2{ mapX + 4.0f, mapY + 2.0f }, g_smallFontDrawSize, 1, YELLOW);

    // --- Info panel ---
    if (!planets.empty())
    {
        const auto& p = planets[static_cast<size_t>(m_selected)];
        const float infoX = mapX;
        const float infoY = mapY + mapH + 18.0f;

        char lines[8][112];
        int n = 0;
        std::snprintf(lines[n++], sizeof(lines[0]), "System %d , %d   Orbit %d", p.x, p.y, p.orbit);
        std::snprintf(lines[n++], sizeof(lines[0]), "Species %d   Seed 0x%04X   Instance 0x%04X",
                      p.species, p.seed, p.instanceOffset);

        if (p.species >= 0 && p.species < static_cast<int>(types.size()))
        {
            const auto& t = types[static_cast<size_t>(p.species)];
            std::snprintf(lines[n++], sizeof(lines[0]),
                          "Surface type %u   Mass %u   Life seed %u",
                          t.surftype, t.mass, t.lseed);
            std::snprintf(lines[n++], sizeof(lines[0]),
                          "CMAP row %d   Atmo dens %u   Activity %u",
                          m_archive.SelectColorMapRow(p.species), t.atmoDensity, t.atmoActivity);
        }

        if (p.species == 18)
            std::snprintf(lines[n++], sizeof(lines[0]), "EARTH — fixed EARTH resource map");

        for (int i = 0; i < n; ++i)
        {
            DrawOutlinedText(g_smallFont, lines[i],
                             Vector2{ infoX, infoY + lineH * static_cast<float>(i) },
                             g_smallFontDrawSize, 1, Color{ 200, 210, 230, 255 });
        }
    }

    DrawOutlinedText(g_smallFont,
                     "Up/Down browse  1: 125,100 o1  E: Earth  V: view  ESC: title",
                     Vector2{ 8.0f, screenH - 14.0f }, g_smallFontDrawSize, 1, Color{ 140, 150, 170, 255 });

    if (!m_status.empty())
    {
        DrawOutlinedText(g_smallFont, m_status, Vector2{ screenW * 0.42f, 6.0f }, g_smallFontDrawSize, 1,
                         Color{ 160, 200, 160, 255 });
    }
}
