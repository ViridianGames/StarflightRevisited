#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// Faithful parser for Starflight 1 STARA.COM / STARB.COM.
// Directory, INSTANCE tree, planet types, starsystems, and planet seeds
// match the layout reverse-engineered from the original game.

namespace Starflight {

constexpr int kStarfltSize = 54183;   // the only STARFLT.COM build supported
constexpr int kStaraSize = 256000;
constexpr int kStarbSize = 362496;

// The text decoder's branch table, inside STARFLT.COM. Each node is two bytes,
// one per bit value. An entry without bit 7 set is a character (ASCII); one with
// bit 7 set moves to the node (entry & 0x7F) * 2 bytes further on.
constexpr int kTextTableOffset = 0xBBB1;
constexpr int kTextTableSize = 100;

// The colour tables, inside STARFLT.COM. Each named colour (BLACK, DK-BLUE,
// ..., WHITE) has a CGA value and an EGA value at the same index. Pictures
// store CGA values; the game maps them to EGA when it draws in EGA mode.
constexpr int kCgaColorTableOffset = 0x4EBB;
constexpr int kEgaColorTableOffset = 0x4ECD;
constexpr int kColorTableSize = 16;

constexpr uint8_t kClassBox = 0x0b;
constexpr uint8_t kClassStarsystem = 0x17;
constexpr uint8_t kClassStar = 0x18;
constexpr uint8_t kClassMessage = 0x1b;
constexpr uint8_t kClassPlanet = 0x20;
constexpr uint8_t kClassString = 0x30;

// Every INSTANCE record starts with this header: three 24-bit links into
// STARB (next sibling, previous sibling, first child), the class and the
// species. The class number is the index of the class's DIRECTORY entry, and
// that entry's lsize is the length of the class's data after the header.
constexpr int kInstanceHeaderSize = 11;

// STRING records with this species hold compressed text: after the byte count
// come the character count and then the encoded bits. Any other species is a
// plain string, its characters right after the byte count.
constexpr uint8_t kCompressedStringSpecies = 0x20;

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
    int parent = -1;    // index into Instances(), -1 for the top level
    int depth = 0;
};

// The stored fields of a PLANET record (a planet type). The rest of the record
// (minerals, temperatures, atmosphere) is worked out when the player arrives,
// and is zero in the stored data. StarflightFields.cpp lists every field.
struct PlanetType {
    int idx = 0;
    uint8_t sizeClass = 0;      // picks the mass range at set-up
    uint8_t surftype = 0;       // 1 gas, 2 liquid, 3 frozen, 4 molten, 5 rock
    uint16_t mass = 0;
    uint8_t lseed = 0;          // life seed; the science screen shows it as bio density
    uint16_t regionSeed = 0;
    uint16_t tseed = 0;         // used as mercator seed when species >= 18
    uint8_t mineralDensity = 0;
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
    bool Load(const std::string& starfltPath, const std::string& staraPath, const std::string& starbPath);
    bool LoadFromDirectory(const std::string& dir); // expects STARFLT.COM, STARA.COM and STARB.COM

    // The raw data files. A game in progress changes its own copy of them
    // (the original keeps the whole world there); call Reparse() after changes
    // that move instances or records, so the tree and catalogs match again.
    const std::vector<uint8_t>& StaraData() const { return m_stara; }
    const std::vector<uint8_t>& StarbData() const { return m_starb; }
    std::vector<uint8_t>& MutableStara() { return m_stara; }
    std::vector<uint8_t>& MutableStarb() { return m_starb; }
    bool Reparse();
    // Rebuilds only the object tree (after instances are created, moved or
    // deleted); much quicker than Reparse().
    bool ReparseTree();

    // Changing the object tree, as the original's instance words do. Offsets
    // are STARB offsets; each call keeps Instances() up to date.
    //
    // CreateInstance (ICREATE): a new, unlinked instance of the class, its
    // data zeroed. It reuses a deleted instance of the same size from the
    // INACTIVE list, or takes new space as the original allocator does
    // (never across a 1024-byte block). 0 if the world is full.
    int CreateInstance(int classId, int species);
    // *CREATE's placement: 'child' becomes the parent's last child.
    void AppendChild(int parentOffset, int childOffset);
    // IINSERT: 'child' becomes the parent's first child.
    void InsertFirstChild(int parentOffset, int childOffset);
    // IEXTRACT: takes the instance out of its parent's list.
    void ExtractInstance(int offset);
    // IDELETE: takes the instance out and gives it and everything under it
    // to the INACTIVE list for reuse.
    void DeleteInstance(int offset);
    // >INACTIVE for an instance already taken out of the tree.
    void DiscardInstance(int offset);
    // The parent of the instance at 'offset' (0 at the top level).
    int ParentOffset(int offset) const;
    // A writable view of an instance's bytes (header included).
    uint8_t* MutableInstanceBytes(int offset);

    const std::vector<DirEntry>& Directory() const { return m_dir; }
    const std::vector<InstanceNode>& Instances() const { return m_instances; }

    // Object tree helpers. Indexes are into Instances().
    int InstanceIndex(int offset) const;              // -1 if no record starts there
    std::vector<int> Children(int index) const;       // in sibling order
    std::string ClassName(int classId) const;         // the class's DIRECTORY name
    int ClassDataSize(int classId) const;             // bytes after the header (lsize)
    int InstanceSize(const InstanceNode& node) const; // header + data
    const uint8_t* InstanceBytes(const InstanceNode& node) const;

    // A class's fixed-size records ("files" in the original source). Records
    // never cross a 1024-byte block of the data file: a block's leftover bytes
    // are skipped. An instance's species is usually its record number.
    int RecordCount(int classId) const;
    int RecordSize(int classId) const;
    const uint8_t* RecordBytes(int classId, int record) const; // nullptr if out of range
    // The same record, writable (the game changes a few records as it goes,
    // such as an artifact once analysed).
    uint8_t* MutableRecordBytes(int classId, int record);

    // STRING records.
    bool IsCompressedString(const InstanceNode& node) const;
    std::string PlainString(const InstanceNode& node) const;
    // The text of the STRING record at this STARB offset, compressed or plain.
    // Strings need not be in the tree: messages point at strings stored apart.
    std::string StringText(int offset) const;
    // A MESSAGE's text is the STRING its 24-bit field at byte 10 points to.
    int MessageTextOffset(const InstanceNode& node) const; // 0 if not a message

    // Decode charCount characters from compressed text bits.
    std::string DecodeText(const uint8_t* bits, int byteCount, int charCount) const;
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

    // A whole directory entry's data (records * record size bytes), as the
    // game loads it in one piece. nullptr if the entry has no data.
    const uint8_t* FileBytes(int dirIndex, int* size) const;
    // Bytes at a STARB offset; nullptr unless all 'size' bytes are in STARB.
    const uint8_t* StarbBytes(int offset, int size) const;

    // Text compiled into an overlay's code: the first printed string in the
    // overlay that starts with 'startsWith', and the strings printed after it,
    // 'count' in all. Empty if not found. (Used for screens such as the start-up
    // police warning, whose text lives in GAME-OV rather than in the tree.)
    std::vector<std::string> OverlayStrings(const char* overlay, const std::string& startsWith, int count) const;

    // Bytes of an overlay's code or data by their address in the original's
    // memory: an overlay file's header holds the address it loads at (the
    // 16-bit word at offset 4). nullptr unless all 'size' bytes are there.
    const uint8_t* OverlayData(const char* overlay, int address, int size) const;

    // Bytes of STARFLT.COM by their address in the original's memory (a .COM
    // file loads at offset 0x100). The game's variables start with these
    // values in a new game. nullptr unless all 'size' bytes are there.
    const uint8_t* ComData(int address, int size) const;

    // A colour as the game stores it (CGA value) to its EGA palette index.
    int EgaFromCga(int value) const;
    // A named colour's EGA palette index, by its index (BLACK 0 ... WHITE 15).
    int EgaFromColorIndex(int index) const;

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

    std::vector<uint8_t> m_starflt;
    std::array<uint8_t, kTextTableSize> m_textTable{};
    std::array<uint8_t, kColorTableSize> m_cgaColors{};
    std::array<uint8_t, kColorTableSize> m_egaColors{};
    std::vector<uint8_t> m_stara;
    std::vector<uint8_t> m_starb;
    std::vector<DirEntry> m_dir;
    std::vector<InstanceNode> m_instances;
    std::unordered_map<int, int> m_instanceByOffset;
    std::vector<PlanetType> m_planetTypes;
    std::vector<Starsystem> m_starsystems;
    std::vector<Planet> m_planets;
    std::vector<int8_t> m_earthMap;
    std::vector<std::array<uint8_t, 64>> m_cmaps;
    std::string m_error;
};

} // namespace Starflight
