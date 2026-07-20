#include "PlanetGenerator.h"

#include <cstring>

namespace Starflight {

// ---------------------------------------------------------------------------
// Starflight RRND (from FRACT-OV / fract.c):
//   seed = seed * 0x7ABD + 0x1B0F   (16-bit, signed IMUL on AX)
//   result = low + (uint16(seed) * (high - low)) >> 16
// ---------------------------------------------------------------------------

int16_t PlanetGenerator::Rrnd(int16_t low, int16_t high)
{
    // Match 8086 IMUL: signed 16×16, keep low 16 bits of product (AX only).
    const int32_t prod = static_cast<int32_t>(static_cast<int16_t>(m_seed))
                       * static_cast<int32_t>(static_cast<int16_t>(0x7ABD));
    uint16_t ax = static_cast<uint16_t>(prod & 0xFFFF);
    ax = static_cast<uint16_t>(ax + 0x1B0F); // 16-bit wrap
    m_seed = ax;

    const uint16_t range = static_cast<uint16_t>(static_cast<uint16_t>(high) - static_cast<uint16_t>(low));
    const uint32_t product = static_cast<uint32_t>(m_seed) * static_cast<uint32_t>(range);
    const uint16_t dx = static_cast<uint16_t>((product >> 16) & 0xFFFF);
    return static_cast<int16_t>(static_cast<uint16_t>(dx + static_cast<uint16_t>(low)));
}

void PlanetGenerator::Swrap(int& x, int& y) const
{
    // Sphere wrap from FRACT-OV SWRAP — polar folds shift longitude by width/2.
    if (y < 0) {
        y = -(y + 1);
        x += kMercatorWidth / 2;
    } else if (static_cast<unsigned>(y) >= static_cast<unsigned>(kMercatorHeight)) {
        y = kMercatorHeight - y + kMercatorHeight + 1;
        x += kMercatorWidth / 2;
    }

    if (x < 0)
        x += kMercatorWidth;
    else if (static_cast<unsigned>(x) >= static_cast<unsigned>(kMercatorWidth))
        x -= kMercatorWidth;
}

void PlanetGenerator::Normalize(int& x, int& y) const
{
    if (m_sphereWrap)
        Swrap(x, y);

    // Keep indices in-range for the flat buffer after any fold quirks.
    if (y < 0)
        y = 0;
    if (y >= kMercatorHeight)
        y = kMercatorHeight - 1;
    if (x < 0 || x >= kMercatorWidth) {
        x %= kMercatorWidth;
        if (x < 0)
            x += kMercatorWidth;
    }
}

int8_t PlanetGenerator::Get(int x, int y) const
{
    int xx = x, yy = y;
    Normalize(xx, yy);
    return m_map[static_cast<size_t>(yy) * kMercatorWidth + static_cast<size_t>(xx)];
}

void PlanetGenerator::StoreHeight(int x, int y, int8_t h)
{
    int xx = x, yy = y;
    Normalize(xx, yy);

    // Unset marker is byte 0x80 (-128). Real heights are clamped to [-127, 127],
    // so first write wins — same as FRACT_StoreHeight comparing AGet to FNULL.
    int8_t& cell = m_map[static_cast<size_t>(yy) * kMercatorWidth + static_cast<size_t>(xx)];
    if (cell == static_cast<int8_t>(0x80))
        cell = h;
}

int16_t PlanetGenerator::ClampHeight(int32_t v) const
{
    if (v > 0x7F)
        return 0x7F;
    if (v < -0x7F)
        return -0x7F;
    return static_cast<int16_t>(v);
}

int16_t PlanetGenerator::Displacement(int16_t std)
{
    // XYANCHOR is 0 for mercator-gen → simple RRND in [-std, std].
    return Rrnd(static_cast<int16_t>(-std), std);
}

void PlanetGenerator::Midpt(int xll, int yll, int xur, int yur, int& xmid, int& ymid) const
{
    xmid = (xll + xur) >> 1;
    ymid = (yll + yur) >> 1;
}

void PlanetGenerator::XShift(int16_t std, int xll, int xur, int y)
{
    const int16_t a = static_cast<int16_t>(Get(xll, y));
    const int16_t b = static_cast<int16_t>(Get(xur, y));
    const int16_t avg = static_cast<int16_t>((a + b) >> 1);
    const int xmid = (xll + xur) >> 1;
    const int16_t h = ClampHeight(static_cast<int32_t>(avg) + Displacement(std));
    StoreHeight(xmid, y, static_cast<int8_t>(h));
}

void PlanetGenerator::YShift(int16_t std, int yll, int yur, int x)
{
    const int16_t a = static_cast<int16_t>(Get(x, yll));
    const int16_t b = static_cast<int16_t>(Get(x, yur));
    const int16_t avg = static_cast<int16_t>((a + b) >> 1);
    const int ymid = (yll + yur) >> 1;
    const int16_t h = ClampHeight(static_cast<int32_t>(avg) + Displacement(std));
    StoreHeight(x, ymid, static_cast<int8_t>(h));
}

void PlanetGenerator::Edges(int16_t std, int xll, int yll, int xur, int yur, int /*xmid*/, int /*ymid*/)
{
    const bool dy = (yur - yll - 1) > 0;
    const bool dx = (xur - xll - 1) > 0;

    // EDGES in fract.c: when DY>1, if xll==0 YSHIFT(xll); always YSHIFT(xur)
    if (dy) {
        if (xll == 0)
            YShift(std, yll, yur, xll);
        YShift(std, yll, yur, xur);
    }
    if (dx) {
        if (yll == 0)
            XShift(std, xll, xur, yll);
        XShift(std, xll, xur, yur);
    }
}

void PlanetGenerator::Center(int16_t std, int xll, int yll, int xur, int yur, int xmid, int ymid)
{
    const bool dy = (yur - yll - 1) > 0;
    const bool dx = (xur - xll - 1) > 0;
    if (!(dy && dx))
        return;

    // Average of four edge midpoints, then displace into the cell center.
    const int16_t s0 = static_cast<int16_t>(Get(xmid, yll));
    const int16_t s1 = static_cast<int16_t>(Get(xmid, yur));
    const int16_t s2 = static_cast<int16_t>(Get(xll, ymid));
    const int16_t s3 = static_cast<int16_t>(Get(xur, ymid));
    const int16_t avg = static_cast<int16_t>((s0 + s1 + s2 + s3) >> 2);
    const int16_t h = ClampHeight(static_cast<int32_t>(avg) + Displacement(std));
    StoreHeight(xmid, ymid, static_cast<int8_t>(h));
}

int16_t PlanetGenerator::NewStd(int16_t std) const
{
    // NEWSTD: ax = (std * RATIO_lo) / RATIO_hi ; if <= 0 then 1
    uint32_t ax = static_cast<uint32_t>(static_cast<uint16_t>(std));
    ax = (ax * static_cast<uint32_t>(m_ratioDen)) / static_cast<uint32_t>(m_ratioNum);
    if (static_cast<int32_t>(ax) <= 0)
        ax = 1;
    return static_cast<int16_t>(ax);
}

void PlanetGenerator::Fractal(int16_t std, int xll, int yll, int xur, int yur)
{
    const bool dx = (xur - xll - 1) > 0;
    const bool dy = (yur - yll - 1) > 0;
    if (!dx && !dy)
        return;

    int xmid = 0, ymid = 0;
    Midpt(xll, yll, xur, yur, xmid, ymid);
    Edges(std, xll, yll, xur, yur, xmid, ymid);
    Center(std, xll, yll, xur, yur, xmid, ymid);
    const int16_t nextStd = NewStd(std);

    Fractal(nextStd, xll, yll, xmid, ymid);
    Fractal(nextStd, xmid, yll, xur, ymid);
    Fractal(nextStd, xll, ymid, xmid, yur);
    Fractal(nextStd, xmid, ymid, xur, yur);
}

std::vector<int8_t> PlanetGenerator::GenerateMercator(uint16_t seed)
{
    // MERCATOR-GEN entry point (FRACT-OV).
    m_seed = seed;
    m_globalSeed = seed;
    m_std = kMercatorScale;
    m_ratioNum = kMercatorRatioHi; // divisor  0x7fff
    m_ratioDen = kMercatorRatioLo; // multiply 0x5192
    m_sphereWrap = true;

    m_map.assign(static_cast<size_t>(kMercatorWidth * kMercatorHeight),
                 static_cast<int8_t>(0x80)); // FILLARRAY FNULL

    // GENANCHORS: four RRND values in [-STD, STD]
    const int16_t h0 = Rrnd(static_cast<int16_t>(-m_std), m_std);
    const int16_t h1 = Rrnd(static_cast<int16_t>(-m_std), m_std);
    const int16_t h2 = Rrnd(static_cast<int16_t>(-m_std), m_std);
    const int16_t h3 = Rrnd(static_cast<int16_t>(-m_std), m_std);

    // SETANCHORS — stack LIFO: last RRND applied first
    //   (XUR,YLL)=(48,0), (XUR,YUR)=(48,23), (XLL,YUR)=(0,23), (XLL,YLL)=(0,0)
    constexpr int xll = 0, yll = 0, xur = 48, yur = 23;
    StoreHeight(xur, yll, static_cast<int8_t>(h3));
    StoreHeight(xur, yur, static_cast<int8_t>(h2));
    StoreHeight(xll, yur, static_cast<int8_t>(h1));
    StoreHeight(xll, yll, static_cast<int8_t>(h0));

    Fractal(m_std, xll, yll, xur, yur);
    return m_map;
}

void PlanetGenerator::ApplyEarthMap(std::vector<int8_t>& map, const std::vector<int8_t>& earthMap)
{
    if (earthMap.size() < map.size())
        return;
    std::memcpy(map.data(), earthMap.data(), map.size());
}

int PlanetGenerator::HeightToColorIndex(int8_t height, const char* palette64)
{
    int c = static_cast<int>(height);
    c = (c < 0) ? 0 : ((c >> 1) & 0x38);
    if (!palette64)
        return c;
    return palette64[c] & 0x0F;
}

} // namespace Starflight
