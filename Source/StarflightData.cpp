#include "StarflightData.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <unordered_map>

namespace Starflight {
namespace {

uint32_t Read24(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0])
         | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16);
}

int CountSetBits(int n)
{
    int c = 0;
    while (n) {
        n &= n - 1;
        ++c;
    }
    return c;
}

bool ReadFile(const std::string& path, std::vector<uint8_t>& out, size_t expected)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    out.resize(expected);
    f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(expected));
    return f.gcount() == static_cast<std::streamsize>(expected);
}

} // namespace

bool DataArchive::LoadFromDirectory(const std::string& dir)
{
    const char sep = (dir.empty() || dir.back() == '/' || dir.back() == '\\') ? '\0' : '/';
    std::string base = dir;
    if (sep)
        base.push_back(sep);
    return Load(base + "STARA.COM", base + "STARB.COM");
}

bool DataArchive::Load(const std::string& staraPath, const std::string& starbPath)
{
    m_error.clear();
    m_dir.clear();
    m_instances.clear();
    m_planetTypes.clear();
    m_starsystems.clear();
    m_planets.clear();
    m_earthMap.clear();

    if (!ReadFile(staraPath, m_stara, kStaraSize)) {
        m_error = "Failed to read STARA.COM (" + staraPath + ")";
        return false;
    }
    if (!ReadFile(starbPath, m_starb, kStarbSize)) {
        m_error = "Failed to read STARB.COM (" + starbPath + ")";
        return false;
    }

    if (!ParseDirectory())
        return false;
    if (!ParsePlanetTypes())
        return false;
    if (!ParseEarthMap())
        return false;
    if (!ParseColorMaps())
        return false;
    if (!ParseInstanceTree())
        return false;
    if (!BuildGalaxyCatalog())
        return false;

    return true;
}

int DataArchive::HeightToPaletteSlot(int8_t height)
{
    // extractplanets: c = height; if c<0 then 0 else (c>>1)&0x38
    if (height < 0)
        return 0;
    return (static_cast<int>(height) >> 1) & 0x38;
}

int DataArchive::HeightToEgaIndex(int8_t height, const uint8_t* palette64)
{
    if (!palette64)
        return 0;
    const int slot = HeightToPaletteSlot(height);
    return palette64[slot] & 0x0F;
}

void DataArchive::EgaIndexToRgb(int ega, uint8_t& r, uint8_t& g, uint8_t& b)
{
    const int c = kEgaColorTable[ega & 0x0F];
    r = static_cast<uint8_t>((c >> 16) & 0xFF);
    g = static_cast<uint8_t>((c >> 8) & 0xFF);
    b = static_cast<uint8_t>(c & 0xFF);
}

int DataArchive::SelectColorMapRow(int species) const
{
    // GetColorMap() from extractplanets.c — returns clrmap, used as cmap[clrmap+9].
    uint8_t surftype = 2;
    uint8_t lseed = 0;
    if (species >= 0 && species < static_cast<int>(m_planetTypes.size()))
    {
        surftype = m_planetTypes[static_cast<size_t>(species)].surftype;
        lseed = m_planetTypes[static_cast<size_t>(species)].lseed;
    }

    int clrmap = 2;
    switch (surftype)
    {
    case 4: clrmap = 4; break;
    case 1: clrmap = 5; break;
    case 3: clrmap = 3; break;
    default:
        clrmap = ((lseed & 0xFF) != 0) ? 1 : 2;
        break;
    }
    return clrmap + 9;
}

const uint8_t* DataArchive::ColorMapForSpecies(int species) const
{
    const int row = SelectColorMapRow(species);
    if (row < 0 || row >= static_cast<int>(m_cmaps.size()))
        return nullptr;
    return m_cmaps[static_cast<size_t>(row)].data();
}

const DirEntry* DataArchive::FindDir(const char* name) const
{
    for (const auto& e : m_dir) {
        // names are space-padded 12 chars
        bool match = true;
        for (int i = 0; i < 12; ++i) {
            char a = e.name[i];
            char b = name[i];
            if (b == '\0') {
                // remaining must be spaces
                if (a != ' ' && a != '\0')
                    match = false;
                break;
            }
            if (a != b) {
                match = false;
                break;
            }
        }
        if (match)
            return &e;
    }
    return nullptr;
}

const uint8_t* DataArchive::GetDataAtCombined(int combinedOffset, int* outFileOffset) const
{
    if (combinedOffset >= kStaraSize) {
        int off = combinedOffset - kStaraSize;
        if (outFileOffset)
            *outFileOffset = off;
        if (off < 0 || off >= static_cast<int>(m_starb.size()))
            return nullptr;
        return m_starb.data() + off;
    }
    if (outFileOffset)
        *outFileOffset = combinedOffset;
    if (combinedOffset < 0 || combinedOffset >= static_cast<int>(m_stara.size()))
        return nullptr;
    return m_stara.data() + combinedOffset;
}

bool DataArchive::ParseDirectory()
{
    // 4 pages x 48 entries x 21 bytes at the start of STARA
    for (int page = 0; page < 4; ++page) {
        for (int i = 0; i < 48; ++i) {
            const int off = page * 1024 + i * 21;
            DirEntry e;
            e.idx = static_cast<int>(m_dir.size());
            std::memcpy(e.name, m_stara.data() + off, 12);
            e.name[12] = '\0';
            e.fileno = m_stara[off + 12];
            const uint16_t startPara = static_cast<uint16_t>(m_stara[off + 13] | (m_stara[off + 14] << 8));
            const uint16_t endPara = static_cast<uint16_t>(m_stara[off + 15] | (m_stara[off + 16] << 8));
            e.nblocks = m_stara[off + 17] | (m_stara[off + 18] << 8);
            e.blocksize = m_stara[off + 19];
            e.lsize = m_stara[off + 20];
            e.start = static_cast<int>(startPara) * 16;
            e.end = static_cast<int>(endPara) * 16;
            e.size = ((static_cast<int>(endPara) - static_cast<int>(startPara)) + 1) * 16;
            m_dir.push_back(e);
        }
    }
    return true;
}

bool DataArchive::ParsePlanetTypes()
{
    const DirEntry* de = FindDir("PLANET");
    if (!de) {
        m_error = "PLANET directory entry not found";
        return false;
    }

    int fileOff = 0;
    const uint8_t* base = GetDataAtCombined(de->start, &fileOff);
    if (!base) {
        m_error = "PLANET data out of range";
        return false;
    }

    // GOG / common PC releases insert 14 bytes of 0x20 padding between planet
    // type records 34 and 35 in the PLANET table. Detect and skip that gap so
    // species 35..60 keep the correct tseed (terrain seed) values.
    int gapBytes = 0;
    if (de->nblocks > 35 && de->blocksize >= 22) {
        const uint8_t* at35 = base + 35 * de->blocksize;
        bool looksPadded = true;
        for (int b = 0; b < 14; ++b) {
            if (at35[b] != 0x20) {
                looksPadded = false;
                break;
            }
        }
        // Real type-35 record starts with d1/surftype small values, not 0x20.
        if (looksPadded && at35[14] != 0x20)
            gapBytes = 14;
    }

    auto readType = [](int idx, const uint8_t* rec) {
        PlanetType t;
        t.idx = idx;
        std::memcpy(t.raw, rec, 22);
        t.d1 = rec[0x0];
        t.surftype = rec[0x1];
        t.mass = static_cast<uint16_t>(rec[0x2] | (rec[0x3] << 8));
        t.lseed = rec[0x4];
        t.tseed = static_cast<uint16_t>(rec[0x7] | (rec[0x8] << 8));
        t.min = rec[0x9];
        t.coldest = rec[0xf];
        t.warmest = rec[0x10];
        t.atmoActivity = static_cast<uint16_t>(rec[0x11] | (rec[0x12] << 8));
        t.atmoDensity = rec[0x13];
        return t;
    };

    m_planetTypes.reserve(de->nblocks);
    for (int i = 0; i < de->nblocks; ++i) {
        int offset = i * de->blocksize + ((i >= 35) ? gapBytes : 0);
        const uint8_t* rec = base + offset;
        // Bounds check against the owning file blob.
        const uint8_t* fileEnd = (de->start >= kStaraSize)
            ? m_starb.data() + m_starb.size()
            : m_stara.data() + m_stara.size();
        if (rec + 22 > fileEnd) {
            m_error = "PLANET record out of range";
            return false;
        }
        m_planetTypes.push_back(readType(i, rec));
    }
    return true;
}

bool DataArchive::ParseEarthMap()
{
    const DirEntry* de = FindDir("EARTH");
    if (!de) {
        m_error = "EARTH directory entry not found";
        return false;
    }
    const uint8_t* data = GetDataAtCombined(de->start);
    if (!data) {
        m_error = "EARTH data out of range";
        return false;
    }
    constexpr int n = 48 * 24;
    m_earthMap.resize(n);
    for (int i = 0; i < n; ++i)
        m_earthMap[i] = static_cast<int8_t>(data[i]);
    return true;
}

bool DataArchive::ParseColorMaps()
{
    // Known-good CMAP rows from reverse-eng (used if on-disk CMAP is padded/corrupt).
    // Only rows 9–14 are used for planet mercator coloring.
    static const uint8_t kFallbackCmap[][64] = {
        // 0–8: CGA-style maps (not used for planet scans)
        {0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x11,0x11,0x11,0x11,0x11,0x11,0x11,0x11,0xbb,0xbb,0xbb,0xbb,0xbb,0xbb,0xbb,0xbb,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0x99,0x99,0x99,0x99,0x99,0x99,0x99,0x99,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
        {0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xbb,0xbb,0xbb,0xbb,0xbb,0xbb,0xbb,0xbb,0x99,0x99,0x99,0x99,0x99,0x99,0x99,0x99,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
        {0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
        {0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22},
        {0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc},
        {0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x11,0x11,0x11,0x11,0x11,0x11,0x11,0x11,0x99,0x99,0x99,0x99,0x99,0x99,0x99,0x99,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
        {0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
        {0x22,0x22,0x22,0x22,0x22,0x22,0x22,0x22,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0x77,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
        {0x44,0x44,0x44,0x44,0x44,0x44,0x44,0x44,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa},
        // 9–14: planet mercator palettes (EGA indices)
        {0xee,0xee,0xee,0xee,0xee,0xee,0xee,0xee,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa},
        {0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f},
        {0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f},
        {0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x09,0x09,0x09,0x09,0x09,0x09,0x09,0x09,0x05,0x05,0x05,0x05,0x05,0x05,0x05,0x05,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0x0f},
        {0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x07},
        {0x0c,0x0c,0x0c,0x0c,0x0c,0x0c,0x0c,0x0c,0x05,0x05,0x05,0x05,0x05,0x05,0x05,0x05,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x0e,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x07},
    };

    m_cmaps.clear();
    m_cmaps.resize(15);
    for (int i = 0; i < 15; ++i)
        std::memcpy(m_cmaps[static_cast<size_t>(i)].data(), kFallbackCmap[i], 64);

    const DirEntry* de = FindDir("CMAP");
    if (!de || de->nblocks <= 0 || de->blocksize < 64)
        return true; // fallback is fine

    const uint8_t* base = GetDataAtCombined(de->start);
    if (!base)
        return true;

    const int n = std::min(de->nblocks, 15);
    for (int i = 0; i < n; ++i)
    {
        const uint8_t* rec = base + i * de->blocksize;
        // Skip padded/corrupt rows (e.g. GOG CMAP row 13 is 0x20 fill)
        int pad = 0;
        for (int b = 0; b < 16; ++b)
            if (rec[b] == 0x20)
                ++pad;
        if (pad >= 12)
            continue;
        std::memcpy(m_cmaps[static_cast<size_t>(i)].data(), rec, 64);
    }
    return true;
}

bool DataArchive::ParseInstanceTree()
{
    // Walk the circular sibling lists starting at the INSTANCE root (0x1006 in STARB).
    // Matches s-macke/starflight-reverse instance.c IterSibling.
    constexpr int kRoot = 0x1006;

    std::unordered_map<int, int> offsetToIndex;
    m_instances.reserve(10000);

    auto readHeader = [&](int addr, InstanceNode& n) -> bool {
        if (addr <= 0 || addr + 11 > static_cast<int>(m_starb.size()))
            return false;
        n.offset = addr;
        n.sib = static_cast<int>(Read24(m_starb.data() + addr + 0));
        n.prev = static_cast<int>(Read24(m_starb.data() + addr + 3));
        n.children = static_cast<int>(Read24(m_starb.data() + addr + 6));
        n.classId = m_starb[addr + 9];
        n.species = m_starb[addr + 10];
        return true;
    };

    // Recursive sibling walk (circular list, stop when we return to first)
    std::function<void(int)> walk = [&](int first) {
        if (first == 0)
            return;
        int addr = first;
        do {
            if (offsetToIndex.count(addr))
                break;

            InstanceNode n;
            if (!readHeader(addr, n))
                break;

            offsetToIndex[addr] = static_cast<int>(m_instances.size());
            m_instances.push_back(n);

            if (n.children != 0)
                walk(n.children);

            addr = n.sib;
            if (addr == 0)
                break;
        } while (addr != first);
    };

    walk(kRoot);

    if (m_instances.empty()) {
        m_error = "INSTANCE tree is empty";
        return false;
    }
    return true;
}

bool DataArchive::BuildGalaxyCatalog()
{
    // Index instances by offset for sibling/child traversal.
    std::unordered_map<int, int> byOffset;
    byOffset.reserve(m_instances.size() * 2);
    for (size_t i = 0; i < m_instances.size(); ++i)
        byOffset[m_instances[i].offset] = static_cast<int>(i);

    auto getIdx = [&](int offset) -> int {
        auto it = byOffset.find(offset);
        if (it == byOffset.end())
            return -1;
        return it->second;
    };

    for (const auto& node : m_instances) {
        if (node.classId != kClassStarsystem)
            continue;

        const uint8_t* buf = m_starb.data() + node.offset;
        Starsystem sys;
        sys.instanceOffset = node.offset;
        sys.species = buf[0xa];
        sys.flareDate = static_cast<int16_t>(
            static_cast<uint16_t>(buf[0xb] | (buf[0xc] << 8)));
        const int rawX = buf[0xd] | (buf[0xe] << 8);
        const int rawY = buf[0xf] | (buf[0x10] << 8);
        sys.x = rawX >> 3;
        sys.y = rawY >> 3;
        sys.orbitMask = buf[0x11];
        sys.loggedMask = buf[0x12];
        sys.nplanets = CountSetBits(sys.orbitMask);
        m_starsystems.push_back(sys);

        if (sys.nplanets == 0)
            continue;

        // Children of starsystem: a circular list of BOX/planet containers.
        // Same logic as extractdata.c ExtractPlanets.
        int nextIdx = getIdx(node.children);
        if (nextIdx < 0)
            continue;

        int orbitMask = sys.orbitMask;
        int orbit = 0;
        for (int j = 0; j < sys.nplanets; ++j) {
            while ((orbitMask & 1) == 0) {
                orbitMask >>= 1;
                ++orbit;
            }
            orbitMask >>= 1;
            ++orbit;

            int planetIdx = nextIdx;
            if (planetIdx >= 0 && m_instances[planetIdx].classId == kClassBox) {
                planetIdx = getIdx(m_instances[nextIdx].children);
                if (planetIdx >= 0 && m_instances[planetIdx].classId == kClassStar) {
                    nextIdx = getIdx(m_instances[nextIdx].sib);
                    if (nextIdx < 0)
                        break;
                    planetIdx = getIdx(m_instances[nextIdx].children);
                }
            }

            if (planetIdx < 0 || m_instances[planetIdx].classId != kClassPlanet) {
                // Unusual layout — skip this orbit slot
                if (nextIdx >= 0)
                    nextIdx = getIdx(m_instances[nextIdx].sib);
                continue;
            }

            const InstanceNode& pnode = m_instances[planetIdx];
            const uint8_t* pbuf = m_starb.data() + pnode.offset;
            const int species = pbuf[0xa];

            Planet p;
            p.instanceOffset = pnode.offset;
            p.starsystemOffset = node.offset;
            p.species = species;
            p.x = sys.x;
            p.y = sys.y;
            p.orbit = orbit;

            // Seed: instance offset for generic planets; species table tseed for specials.
            uint16_t seed = static_cast<uint16_t>(pnode.offset & 0xFFFF);
            if (species >= 18 && species < static_cast<int>(m_planetTypes.size()))
                seed = m_planetTypes[species].tseed;
            p.seed = seed;

            m_planets.push_back(p);

            if (nextIdx >= 0)
                nextIdx = getIdx(m_instances[nextIdx].sib);
        }
    }

    // Sentinel-free; callers use size(). Sort for stable diffs vs reverse-eng dumps.
    std::sort(m_starsystems.begin(), m_starsystems.end(),
              [](const Starsystem& a, const Starsystem& b) {
                  return a.instanceOffset < b.instanceOffset;
              });
    std::sort(m_planets.begin(), m_planets.end(),
              [](const Planet& a, const Planet& b) {
                  if (a.x != b.x)
                      return a.x < b.x;
                  if (a.y != b.y)
                      return a.y < b.y;
                  return a.orbit < b.orbit;
              });

    return true;
}

} // namespace Starflight
