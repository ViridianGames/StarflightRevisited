#pragma once

#include <cstdint>
#include <vector>

namespace Starflight {

// Original mercator heightmap dimensions (MERCATOR array in FRACT-OV).
constexpr int kMercatorWidth = 48;
constexpr int kMercatorHeight = 24;

// Faithful port of Starflight 1's mercator-gen midpoint-displacement fractal.
// LCG: seed = seed * 0x7ABD + 0x1B0F  (signed 16-bit multiply)
// Output is a 48x24 signed height field (same as the original MERCATOR array).
class PlanetGenerator {
public:
    // Generate heightmap for the given 16-bit seed (from planet catalog).
    // Matches:  <seed> mercator-gen
    std::vector<int8_t> GenerateMercator(uint16_t seed);

    // Species 18 (Earth) uses the hardcoded EARTH resource instead of fractal.
    void ApplyEarthMap(std::vector<int8_t>& map, const std::vector<int8_t>& earthMap);

    // Color index from height for a given surface type / life seed, matching
    // the extractplanets colormap selection (for preview / verification).
    // Returns EGA palette index 0..15 when cmap is provided as 64-byte rows.
    static int HeightToColorIndex(int8_t height, const char* palette64);

private:
    uint16_t m_seed = 0;
    uint16_t m_globalSeed = 0;
    int16_t m_std = 0;
    uint16_t m_ratioNum = 0;
    uint16_t m_ratioDen = 0;
    bool m_sphereWrap = true;

    static constexpr int16_t kFNull = static_cast<int16_t>(0xFF80);
    static constexpr int16_t kMercatorScale = 0x0075; // 117
    static constexpr uint16_t kMercatorRatioHi = 0x7fff;
    static constexpr uint16_t kMercatorRatioLo = 0x5192;

    std::vector<int8_t> m_map;

    int16_t Rrnd(int16_t low, int16_t high);
    void Swrap(int& x, int& y) const;
    void Normalize(int& x, int& y) const;
    int8_t Get(int x, int y) const;
    void StoreHeight(int x, int y, int8_t h);
    int16_t Displacement(int16_t std);
    int16_t ClampHeight(int32_t v) const;
    void Fractal(int16_t std, int xll, int yll, int xur, int yur);
    void Midpt(int xll, int yll, int xur, int yur, int& xmid, int& ymid) const;
    void XShift(int16_t std, int xll, int xur, int y);
    void YShift(int16_t std, int yll, int yur, int x);
    void Edges(int16_t std, int xll, int yll, int xur, int yur, int xmid, int ymid);
    void Center(int16_t std, int xll, int yll, int xur, int yur, int xmid, int ymid);
    int16_t NewStd(int16_t std) const;
};

} // namespace Starflight
