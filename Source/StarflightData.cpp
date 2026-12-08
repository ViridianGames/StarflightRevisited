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

// The whole file, which must be exactly 'expected' bytes long.
bool ReadExactFile(const std::string& path, std::vector<uint8_t>& out, size_t expected)
{
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f || static_cast<size_t>(f.tellg()) != expected)
        return false;
    f.seekg(0);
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
    return Load(base + "STARFLT.COM", base + "STARA.COM", base + "STARB.COM");
}

bool DataArchive::Load(const std::string& starfltPath, const std::string& staraPath, const std::string& starbPath)
{
    m_error.clear();

    if (!ReadExactFile(starfltPath, m_starflt, kStarfltSize))
    {
        m_error = "STARFLT.COM missing or not the 54,183-byte build (" + starfltPath + ")";
        return false;
    }
    std::copy_n(m_starflt.begin() + kTextTableOffset, kTextTableSize, m_textTable.begin());
    std::copy_n(m_starflt.begin() + kCgaColorTableOffset, kColorTableSize, m_cgaColors.begin());
    std::copy_n(m_starflt.begin() + kEgaColorTableOffset, kColorTableSize, m_egaColors.begin());

    if (!ReadFile(staraPath, m_stara, kStaraSize)) {
        m_error = "Failed to read STARA.COM (" + staraPath + ")";
        return false;
    }
    if (!ReadFile(starbPath, m_starb, kStarbSize)) {
        m_error = "Failed to read STARB.COM (" + starbPath + ")";
        return false;
    }

    return Reparse();
}

bool DataArchive::ReparseTree()
{
    m_instances.clear();
    m_instanceByOffset.clear();
    return ParseInstanceTree();
}

namespace
{
    constexpr int kNewSpaceAddress = 0x1000; // VANEWSPACE: next free byte, then the end of the space
    constexpr int kInactiveAddress = 0x1032; // INACTIVE: deleted instances, kept for reuse
    constexpr int kFragmentClass = 0x30;     // a filler for the end of a block (a STRING)

    void Write24(uint8_t* p, int value)
    {
        p[0] = static_cast<uint8_t>(value & 0xFF);
        p[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
        p[2] = static_cast<uint8_t>((value >> 16) & 0xFF);
    }
}

uint8_t* DataArchive::MutableInstanceBytes(int offset)
{
    if (offset <= 0 || offset + kInstanceHeaderSize > static_cast<int>(m_starb.size()))
        return nullptr;
    return m_starb.data() + offset;
}

int DataArchive::ParentOffset(int offset) const
{
    const int index = InstanceIndex(offset);
    if (index < 0)
        return 0;
    const int parent = m_instances[static_cast<size_t>(index)].parent;
    return parent < 0 ? 0 : m_instances[static_cast<size_t>(parent)].offset;
}

void DataArchive::InsertFirstChild(int parentOffset, int childOffset)
{
    uint8_t* parent = MutableInstanceBytes(parentOffset);
    uint8_t* child = MutableInstanceBytes(childOffset);
    if (!parent || !child)
        return;
    const int first = static_cast<int>(Read24(parent + 6));
    if (first == 0)
    {
        Write24(child + 0, childOffset);
        Write24(child + 3, childOffset);
    }
    else
    {
        uint8_t* firstBytes = MutableInstanceBytes(first);
        const int last = static_cast<int>(Read24(firstBytes + 3));
        Write24(child + 0, first);
        Write24(child + 3, last);
        Write24(MutableInstanceBytes(last) + 0, childOffset);
        Write24(firstBytes + 3, childOffset);
    }
    Write24(parent + 6, childOffset);
    ReparseTree();
}

void DataArchive::AppendChild(int parentOffset, int childOffset)
{
    uint8_t* parent = MutableInstanceBytes(parentOffset);
    uint8_t* child = MutableInstanceBytes(childOffset);
    if (!parent || !child)
        return;
    const int first = static_cast<int>(Read24(parent + 6));
    if (first == 0)
    {
        InsertFirstChild(parentOffset, childOffset);
        return;
    }
    // <INSERT before the first child: the end of the circular list.
    uint8_t* firstBytes = MutableInstanceBytes(first);
    const int last = static_cast<int>(Read24(firstBytes + 3));
    Write24(child + 0, first);
    Write24(child + 3, last);
    Write24(MutableInstanceBytes(last) + 0, childOffset);
    Write24(firstBytes + 3, childOffset);
    ReparseTree();
}

void DataArchive::ExtractInstance(int offset)
{
    uint8_t* node = MutableInstanceBytes(offset);
    const int parentOffset = ParentOffset(offset);
    uint8_t* parent = MutableInstanceBytes(parentOffset);
    if (!node || !parent)
        return;
    const int sib = static_cast<int>(Read24(node + 0));
    const int prev = static_cast<int>(Read24(node + 3));
    if (sib == offset)
    {
        Write24(parent + 6, 0);
    }
    else
    {
        Write24(MutableInstanceBytes(prev) + 0, sib);
        Write24(MutableInstanceBytes(sib) + 3, prev);
        if (static_cast<int>(Read24(parent + 6)) == offset)
            Write24(parent + 6, sib);
    }
    Write24(node + 0, 0);
    Write24(node + 3, 0);
    ReparseTree();
}

void DataArchive::DeleteInstance(int offset)
{
    const int index = InstanceIndex(offset);
    if (index < 0)
        return;
    // Everything under it goes too, deepest first.
    for (int child : Children(index))
        DeleteInstance(m_instances[static_cast<size_t>(child)].offset);
    const int size = InstanceSize(m_instances[static_cast<size_t>(InstanceIndex(offset))]) - kInstanceHeaderSize;
    ExtractInstance(offset);
    uint8_t* node = MutableInstanceBytes(offset);
    if (!node)
        return;
    // >INACTIVE: the species becomes the free size.
    node[10] = static_cast<uint8_t>(size);
    Write24(node + 6, 0);
    InsertFirstChild(kInactiveAddress, offset);
}

void DataArchive::DiscardInstance(int offset)
{
    uint8_t* node = MutableInstanceBytes(offset);
    if (!node)
        return;
    node[10] = static_cast<uint8_t>(ClassDataSize(node[9]));
    Write24(node + 6, 0);
    InsertFirstChild(kInactiveAddress, offset);
}

int DataArchive::CreateInstance(int classId, int species)
{
    const int size = ClassDataSize(classId);
    int offset = 0;

    // TRY-INACTIVE: a deleted instance of the same size.
    const int inactive = InstanceIndex(kInactiveAddress);
    if (inactive >= 0)
    {
        for (int child : Children(inactive))
        {
            const InstanceNode& node = m_instances[static_cast<size_t>(child)];
            if (node.species == static_cast<uint8_t>(size) && node.children == 0)
            {
                offset = node.offset;
                ExtractInstance(offset);
                break;
            }
        }
    }

    // TRY-NEWSPACE: the next free bytes, starting a new block (and leaving
    // the old block's end as a filler) when the instance would cross one.
    if (offset == 0)
    {
        uint8_t* space = m_starb.data() + kNewSpaceAddress;
        int next = static_cast<int>(Read24(space));
        const int end = static_cast<int>(Read24(space + 3));
        const int blockSpace = 0x400 - (next % 0x400);
        if (blockSpace < size + kInstanceHeaderSize)
        {
            if (blockSpace > kInstanceHeaderSize && next + blockSpace <= static_cast<int>(m_starb.size()))
            {
                uint8_t* filler = m_starb.data() + next;
                std::fill(filler, filler + blockSpace, 0);
                filler[kInstanceHeaderSize] = static_cast<uint8_t>(blockSpace - kInstanceHeaderSize - 1);
                filler[9] = kFragmentClass;
                filler[10] = static_cast<uint8_t>(blockSpace - kInstanceHeaderSize);
                InsertFirstChild(kInactiveAddress, next);
            }
            next += blockSpace;
        }
        if (next + size + kInstanceHeaderSize > end || next + size + kInstanceHeaderSize > static_cast<int>(m_starb.size()))
            return 0;
        offset = next;
        Write24(space, next + size + kInstanceHeaderSize);
    }

    uint8_t* bytes = m_starb.data() + offset;
    std::fill(bytes, bytes + kInstanceHeaderSize + size, 0);
    bytes[9] = static_cast<uint8_t>(classId);
    bytes[10] = static_cast<uint8_t>(species);
    return offset;
}

bool DataArchive::Reparse()
{
    m_error.clear();
    m_dir.clear();
    m_instances.clear();
    m_instanceByOffset.clear();
    m_planetTypes.clear();
    m_starsystems.clear();
    m_planets.clear();
    m_earthMap.clear();
    m_cmaps.clear();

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
    if (!de)
    {
        m_error = "PLANET directory entry not found";
        return false;
    }
    if (de->blocksize != 22)
    {
        m_error = "PLANET records are not 22 bytes";
        return false;
    }

    m_planetTypes.reserve(de->nblocks);
    for (int i = 0; i < de->nblocks; ++i)
    {
        const uint8_t* rec = RecordBytes(de->idx, i);
        if (!rec)
        {
            m_error = "PLANET record out of range";
            return false;
        }
        PlanetType t;
        t.idx = i;
        std::memcpy(t.raw, rec, 22);
        t.sizeClass = rec[0x0];
        t.surftype = rec[0x1];
        t.mass = static_cast<uint16_t>(rec[0x2] | (rec[0x3] << 8));
        t.lseed = rec[0x4];
        t.regionSeed = static_cast<uint16_t>(rec[0x5] | (rec[0x6] << 8));
        t.tseed = static_cast<uint16_t>(rec[0x7] | (rec[0x8] << 8));
        t.mineralDensity = rec[0x9];
        m_planetTypes.push_back(t);
    }
    return true;
}

const uint8_t* DataArchive::FileBytes(int dirIndex, int* size) const
{
    if (dirIndex < 0 || dirIndex >= static_cast<int>(m_dir.size()))
        return nullptr;
    const DirEntry& de = m_dir[static_cast<size_t>(dirIndex)];
    const int bytes = de.nblocks * de.blocksize;
    if (de.start == 0 || bytes <= 0)
        return nullptr;
    int fileOffset = 0;
    const uint8_t* data = GetDataAtCombined(de.start, &fileOffset);
    const size_t fileSize = de.start >= kStaraSize ? m_starb.size() : m_stara.size();
    if (!data || static_cast<size_t>(fileOffset + bytes) > fileSize)
        return nullptr;
    if (size)
        *size = bytes;
    return data;
}

const uint8_t* DataArchive::StarbBytes(int offset, int size) const
{
    if (offset < 0 || size < 0 || static_cast<size_t>(offset + size) > m_starb.size())
        return nullptr;
    return m_starb.data() + offset;
}

std::vector<std::string> DataArchive::OverlayStrings(const char* overlay, const std::string& startsWith,
                                                    int count) const
{
    // The Forth word (.") prints the string compiled after it: its code
    // address (0x1BDC in this build), a length byte, then the characters.
    constexpr uint8_t kPrintLow = 0xDC;
    constexpr uint8_t kPrintHigh = 0x1B;

    std::vector<std::string> strings;
    const DirEntry* entry = FindDir(overlay);
    int size = 0;
    const uint8_t* code = entry ? FileBytes(entry->idx, &size) : nullptr;
    if (!code)
        return strings;

    auto stringAt = [&](int at, std::string& text)
    {
        if (at + 3 > size || code[at] != kPrintLow || code[at + 1] != kPrintHigh)
            return false;
        const int length = code[at + 2];
        if (length == 0 || at + 3 + length > size)
            return false;
        text.assign(reinterpret_cast<const char*>(code + at + 3), static_cast<size_t>(length));
        for (char c : text)
        {
            if (c < 0x20 || c > 0x7E)
                return false;
        }
        return true;
    };

    int at = 0;
    std::string text;
    for (; at < size; ++at)
    {
        if (stringAt(at, text) && text.compare(0, startsWith.size(), startsWith) == 0)
            break;
    }
    while (at < size && static_cast<int>(strings.size()) < count)
    {
        if (stringAt(at, text))
        {
            strings.push_back(text);
            at += 3 + static_cast<int>(text.size());
        }
        else
        {
            ++at;
        }
    }
    if (static_cast<int>(strings.size()) < count)
        strings.clear();
    return strings;
}

const uint8_t* DataArchive::OverlayData(const char* overlay, int address, int size) const
{
    const DirEntry* entry = FindDir(overlay);
    int fileSize = 0;
    const uint8_t* file = entry ? FileBytes(entry->idx, &fileSize) : nullptr;
    if (!file || fileSize < 6)
        return nullptr;
    const int loadAddress = file[4] | (file[5] << 8);
    const int offset = address - loadAddress;
    if (offset < 0 || size < 0 || offset + size > fileSize)
        return nullptr;
    return file + offset;
}

const uint8_t* DataArchive::ComData(int address, int size) const
{
    const int offset = address - 0x100;
    if (offset < 0 || size < 0 || offset + size > static_cast<int>(m_starflt.size()))
        return nullptr;
    return m_starflt.data() + offset;
}

int DataArchive::EgaFromCga(int value) const
{
    // As the game's C>EGA: the last named colour whose CGA value has the same
    // low four bits.
    for (int i = kColorTableSize - 1; i >= 0; --i)
    {
        if ((m_cgaColors[static_cast<size_t>(i)] & 0x0F) == (value & 0x0F))
            return m_egaColors[static_cast<size_t>(i)] & 0x0F;
    }
    return value & 0x0F;
}

int DataArchive::EgaFromColorIndex(int index) const
{
    return m_egaColors[static_cast<size_t>(index & 0x0F)] & 0x0F;
}

int DataArchive::RecordCount(int classId) const
{
    if (classId < 0 || classId >= static_cast<int>(m_dir.size()) || m_dir[static_cast<size_t>(classId)].blocksize == 0)
        return 0;
    return m_dir[static_cast<size_t>(classId)].nblocks;
}

int DataArchive::RecordSize(int classId) const
{
    if (classId < 0 || classId >= static_cast<int>(m_dir.size()))
        return 0;
    return m_dir[static_cast<size_t>(classId)].blocksize;
}

uint8_t* DataArchive::MutableRecordBytes(int classId, int record)
{
    const uint8_t* bytes = RecordBytes(classId, record);
    if (!bytes)
        return nullptr;
    // RecordBytes points into m_stara or m_starb; find which, writably.
    if (!m_stara.empty() && bytes >= m_stara.data() && bytes < m_stara.data() + m_stara.size())
        return m_stara.data() + (bytes - m_stara.data());
    if (!m_starb.empty() && bytes >= m_starb.data() && bytes < m_starb.data() + m_starb.size())
        return m_starb.data() + (bytes - m_starb.data());
    return nullptr;
}

const uint8_t* DataArchive::RecordBytes(int classId, int record) const
{
    const int count = RecordCount(classId);
    if (record < 0 || record >= count)
        return nullptr;
    const DirEntry& de = m_dir[static_cast<size_t>(classId)];
    if (de.start == 0)
        return nullptr;

    // Offsets inside the owning data file, which is split into 1024-byte
    // blocks. The first block holds as many records as fit before its end;
    // every later block holds 1024 / size records from its start.
    int fileStart = 0;
    if (!GetDataAtCombined(de.start, &fileStart))
        return nullptr;
    constexpr int kBlock = 1024;
    const int size = de.blocksize;
    const int firstBytes = (kBlock - fileStart % kBlock) % kBlock;
    const int firstCount = firstBytes / size;
    const int perBlock = kBlock / size;

    int offset = 0;
    if (record < firstCount)
        offset = de.start + record * size;
    else
    {
        const int later = record - firstCount;
        offset = de.start + firstBytes + (later / perBlock) * kBlock + (later % perBlock) * size;
    }

    int fileOffset = 0;
    const uint8_t* bytes = GetDataAtCombined(offset, &fileOffset);
    const size_t fileSize = de.start >= kStaraSize ? m_starb.size() : m_stara.size();
    if (!bytes || static_cast<size_t>(fileOffset + size) > fileSize)
        return nullptr;
    return bytes;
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
    // Walk the circular sibling lists starting at the INSTANCE root (0x1006 in STARB),
    // depth first, recording each record's parent and depth.
    constexpr int kRoot = 0x1006;

    m_instances.reserve(4096);

    auto readHeader = [&](int addr, InstanceNode& n) -> bool
    {
        if (addr <= 0 || addr + kInstanceHeaderSize > static_cast<int>(m_starb.size()))
            return false;
        n.offset = addr;
        n.sib = static_cast<int>(Read24(m_starb.data() + addr + 0));
        n.prev = static_cast<int>(Read24(m_starb.data() + addr + 3));
        n.children = static_cast<int>(Read24(m_starb.data() + addr + 6));
        n.classId = m_starb[addr + 9];
        n.species = m_starb[addr + 10];
        return true;
    };

    // Circular list: stop when we come back to the first sibling.
    std::function<void(int, int, int)> walk = [&](int first, int parent, int depth)
    {
        if (first == 0)
            return;
        int addr = first;
        do
        {
            if (m_instanceByOffset.count(addr))
                break;

            InstanceNode n;
            if (!readHeader(addr, n))
                break;
            n.parent = parent;
            n.depth = depth;

            const int index = static_cast<int>(m_instances.size());
            m_instanceByOffset[addr] = index;
            m_instances.push_back(n);

            if (n.children != 0)
                walk(n.children, index, depth + 1);

            addr = n.sib;
            if (addr == 0)
                break;
        } while (addr != first);
    };

    walk(kRoot, -1, 0);

    if (m_instances.empty())
    {
        m_error = "INSTANCE tree is empty";
        return false;
    }
    return true;
}

int DataArchive::InstanceIndex(int offset) const
{
    auto it = m_instanceByOffset.find(offset);
    return (it == m_instanceByOffset.end()) ? -1 : it->second;
}

std::vector<int> DataArchive::Children(int index) const
{
    std::vector<int> out;
    if (index < 0 || index >= static_cast<int>(m_instances.size()))
        return out;

    const int first = m_instances[static_cast<size_t>(index)].children;
    int addr = first;
    while (addr != 0)
    {
        const int child = InstanceIndex(addr);
        if (child < 0 || out.size() > m_instances.size())
            break;
        out.push_back(child);
        addr = m_instances[static_cast<size_t>(child)].sib;
        if (addr == first)
            break;
    }
    return out;
}

std::string DataArchive::ClassName(int classId) const
{
    if (classId < 0 || classId >= static_cast<int>(m_dir.size()))
        return "?";
    std::string name = m_dir[static_cast<size_t>(classId)].name;
    while (!name.empty() && (name.back() == ' ' || name.back() == '\0'))
        name.pop_back();
    return name;
}

int DataArchive::ClassDataSize(int classId) const
{
    if (classId < 0 || classId >= static_cast<int>(m_dir.size()))
        return 0;
    return m_dir[static_cast<size_t>(classId)].lsize;
}

int DataArchive::InstanceSize(const InstanceNode& node) const
{
    // A STRING's length comes from its own count byte.
    if (node.classId == kClassString)
    {
        if (node.offset + kInstanceHeaderSize >= static_cast<int>(m_starb.size()))
            return kInstanceHeaderSize;
        return kInstanceHeaderSize + 1 + m_starb[static_cast<size_t>(node.offset + kInstanceHeaderSize)];
    }
    return kInstanceHeaderSize + ClassDataSize(node.classId);
}

const uint8_t* DataArchive::InstanceBytes(const InstanceNode& node) const
{
    if (node.offset < 0 || node.offset + InstanceSize(node) > static_cast<int>(m_starb.size()))
        return nullptr;
    return m_starb.data() + node.offset;
}

bool DataArchive::IsCompressedString(const InstanceNode& node) const
{
    return node.classId == kClassString && node.species == kCompressedStringSpecies;
}

std::string DataArchive::PlainString(const InstanceNode& node) const
{
    if (node.classId != kClassString || IsCompressedString(node))
        return "";
    return StringText(node.offset);
}

std::string DataArchive::StringText(int offset) const
{
    if (offset <= 0 || offset + kInstanceHeaderSize + 2 > static_cast<int>(m_starb.size()))
        return "";
    const uint8_t* record = m_starb.data() + offset;
    if (record[9] != kClassString)
        return "";

    const int byteCount = record[kInstanceHeaderSize];
    if (offset + kInstanceHeaderSize + 1 + byteCount > static_cast<int>(m_starb.size()))
        return "";
    const uint8_t* bytes = record + kInstanceHeaderSize + 1;

    if (record[10] != kCompressedStringSpecies)
        return std::string(reinterpret_cast<const char*>(bytes), static_cast<size_t>(byteCount));
    if (byteCount < 1)
        return "";
    return DecodeText(bytes + 1, byteCount - 1, bytes[0]);
}

int DataArchive::MessageTextOffset(const InstanceNode& node) const
{
    if (node.classId != kClassMessage)
        return 0;
    return static_cast<int>(Read24(m_starb.data() + node.offset + 10));
}

std::string DataArchive::DecodeText(const uint8_t* bits, int byteCount, int charCount) const
{
    // Bits are read in the order the original decoder reads them: bit 7 of the
    // first byte, then for every later byte its bits 6 down to 0 and then bit 7.
    static const int kLaterByteOrder[8] = { 6, 5, 4, 3, 2, 1, 0, 7 };
    int byteIndex = 0;
    int step = 0;
    auto nextBit = [&]() -> int
    {
        if (byteIndex >= byteCount)
            return -1;
        if (byteIndex == 0)
        {
            byteIndex = 1;
            return (bits[0] >> 7) & 1;
        }
        const int bit = (bits[byteIndex] >> kLaterByteOrder[step]) & 1;
        if (++step == 8)
        {
            step = 0;
            ++byteIndex;
        }
        return bit;
    };

    std::string text;
    text.reserve(static_cast<size_t>(charCount));
    for (int i = 0; i < charCount; ++i)
    {
        int node = 0;
        for (;;)
        {
            const int bit = nextBit();
            if (bit < 0)
                return text; // ran out of bits
            const uint8_t entry = m_textTable[static_cast<size_t>(node + bit)];
            if ((entry & 0x80) == 0)
            {
                text.push_back(static_cast<char>(entry));
                break;
            }
            node += (entry & 0x7F) * 2;
            if (node + 1 >= kTextTableSize)
                return text; // not a valid table walk
        }
    }
    return text;
}

bool DataArchive::BuildGalaxyCatalog()
{
    auto getIdx = [&](int offset) -> int
    {
        return InstanceIndex(offset);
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
