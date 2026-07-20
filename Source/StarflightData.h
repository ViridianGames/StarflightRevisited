#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Faithful parser for Starflight 1 STARA.COM / STARB.COM.
// Directory, INSTANCE tree, planet types, starsystems, and planet seeds
// match the layout reverse-engineered from the original game.

namespace Starflight {

constexpr int kStaraSize = 256000;
constexpr int kStarbSize = 362496;

constexpr uint8_t kClassBox = 0x0b;
constexpr uint8_t kClassStarsystem = 0x17;
constexpr uint8_t kClassStar = 0x18;
constexpr uint8_t kClassPlanet = 0x20;

struct DirEntry {
    int idx = 0;
    char name[13]{};
    int fileno = 0;
    int start = 0;      // byte offset in combined STARA+STARB address space
    int end = 0;
    int size = 0;
    int nblocks = 0;
    int blocksize = 0;
    int lsize = 0;
};

struct InstanceNode {
    int offset = 0;     // byte offset inside STARB.COM
    int sib = 0;
    int prev = 0;
    int children = 0;
    uint8_t classId = 0;
    uint8_t species = 0;
};

struct PlanetType {
    int idx = 0;
    uint8_t d1 = 0;
    uint8_t surftype = 0;
    uint16_t mass = 0;
    uint8_t lseed = 0;
    uint16_t tseed = 0; // used as mercator seed when species >= 18
    uint8_t min = 0;
    uint8_t coldest = 0;
    uint8_t warmest = 0;
    uint16_t atmoActivity = 0;
    uint8_t atmoDensity = 0;
    // raw 22-byte record for anything else we need later
    uint8_t raw[22]{};
};

struct Starsystem {
    int instanceOffset = 0;
    int species = 0;
    int x = 0;          // galaxy map coords (after >> 3)
    int y = 0;
    int nplanets = 0;
    int orbitMask = 0;
    int loggedMask = 0;
    int flareDate = 0;
};

struct Planet {
    int instanceOffset = 0;
    int starsystemOffset = 0;
    int species = 0;
    int x = 0;          // same coords as parent starsystem
    int y = 0;
    int orbit = 0;      // 1..8
    uint16_t seed = 0;  // seed passed to mercator-gen
};

class DataArchive {
public:
    bool Load(const std::string& staraPath, const std::string& starbPath);
    bool LoadFromDirectory(const std::string& dir); // expects STARA.COM + STARB.COM

    const std::vector<DirEntry>& Directory() const { return m_dir; }
    const std::vector<InstanceNode>& Instances() const { return m_instances; }
    const std::vector<PlanetType>& PlanetTypes() const { return m_planetTypes; }
    const std::vector<Starsystem>& Starsystems() const { return m_starsystems; }
    const std::vector<Planet>& Planets() const { return m_planets; }

    // EARTH resource is a fixed 48x24 map (species 18 / Sol III)
    const std::vector<int8_t>& EarthMap() const { return m_earthMap; }

    // CMAP: 15 rows × 64 bytes. Planet scans use rows 9..14 via SelectColorMapRow().
    const std::vector<std::array<uint8_t, 64>>& ColorMaps() const { return m_cmaps; }

    // Same selection as extractplanets GetColorMap() — returns absolute CMAP row index.
    int SelectColorMapRow(int species) const;
    const uint8_t* ColorMapForSpecies(int species) const; // 64 bytes, or nullptr

    // Classic EGA 16-color table used by Starflight (0xRRGGBB packing as in reverse-eng).
    static constexpr int kEgaColorTable[16] = {
        0x000000, // 0 black
        0x0000AA, // 1 blue
        0x00AA00, // 2 green
        0x00AAAA, // 3 cyan
        0xAA0000, // 4 red
        0xAA00AA, // 5 magenta
        0xAA5500, // 6 brown
        0xAAAAAA, // 7 light gray
        0x555555, // 8 dark gray
        0x5555FF, // 9 light blue
        0x55FF55, // 10 light green
        0x55FFFF, // 11 light cyan
        0xFF5555, // 12 light red
        0xFF55FF, // 13 light magenta
        0xFFFF55, // 14 yellow
        0xFFFFFF, // 15 white
    };

    // Height → EGA index → RGB, matching extractplanets coloring.
    static int HeightToPaletteSlot(int8_t height); // 0,8,16,...,56
    static int HeightToEgaIndex(int8_t height, const uint8_t* palette64);
    static void EgaIndexToRgb(int ega, uint8_t& r, uint8_t& g, uint8_t& b);

    const DirEntry* FindDir(const char* name) const;
    const uint8_t* GetDataAtCombined(int combinedOffset, int* outFileOffset = nullptr) const;

    const std::string& LastError() const { return m_error; }

private:
    bool ParseDirectory();
    bool ParsePlanetTypes();
    bool ParseEarthMap();
    bool ParseColorMaps();
    bool ParseInstanceTree();
    bool BuildGalaxyCatalog();

    std::vector<uint8_t> m_stara;
    std::vector<uint8_t> m_starb;
    std::vector<DirEntry> m_dir;
    std::vector<InstanceNode> m_instances;
    std::vector<PlanetType> m_planetTypes;
    std::vector<Starsystem> m_starsystems;
    std::vector<Planet> m_planets;
    std::vector<int8_t> m_earthMap;
    std::vector<std::array<uint8_t, 64>> m_cmaps;
    std::string m_error;
};

} // namespace Starflight
