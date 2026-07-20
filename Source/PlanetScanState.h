#pragma once

#include "../Geist/Source/State.h"
#include "PlanetGenerator.h"
#include "StarflightData.h"
#include "raylib.h"

#include <cstdint>
#include <string>
#include <vector>

// Browse STARA/STARB planets and view their mercator surface scans.
class PlanetScanState : public State
{
public:
    PlanetScanState() = default;
    ~PlanetScanState() override = default;

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    enum class ViewMode
    {
        Height = 0, // greyscale elevation
        Terrain     // simple land / sea coloring
    };

    bool EnsureDataLoaded();
    void SelectPlanet(int index);
    void RebuildMapTexture();
    void UnloadMapTexture();
    Color HeightToTerrainColor(int8_t height) const;
    Color HeightToScanColor(int8_t height, int species) const;
    void DrawLegendBar(float x, float y, float w, float h, int species) const;

    Starflight::DataArchive m_archive;
    Starflight::PlanetGenerator m_generator;
    bool m_dataLoaded = false;
    std::string m_status;

    int m_selected = 0;
    int m_listScroll = 0;
    ViewMode m_viewMode = ViewMode::Terrain;

    std::vector<int8_t> m_heightMap;
    Texture2D m_mapTexture{};
    bool m_hasTexture = false;
};
