#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "StarflightData.h"

// Saved games.
//
// The original game kept the whole world in its data files and saved by
// writing the changed 1024-byte blocks of STARA.COM and STARB.COM back over
// them, plus a copy of its in-memory variables. So there was one save, and a
// new game meant restoring the original files.
//
// Here the player's original files are never written. A World starts as a
// copy of them; a save file holds the blocks the game has changed since then,
// plus the game's own variables. Loading starts from the originals again and
// puts the saved blocks back.
//
// Save file: "SFRSAVE1" then chunks, each a 4-character id, a u32 length and
// that many bytes (little-endian throughout; unknown chunks are skipped):
//   INFO  u16 info version, string name, i64 saved-at (Unix time), u8 kind,
//         string summary
//   ORIG  CRC-32 of the original STARA.COM and STARB.COM the save was made from
//   BLKA  changed STARA blocks: u32 count, then per block u32 index + 1024 bytes
//   BLKB  the same for STARB
//   VARS  u32 count, then per variable: string name, u8 type, value
// Strings are a u16 length and the characters.

namespace Starflight {

// Named values the game keeps outside the data files (the original kept these
// in memory). Numbers and strings, so systems can add their own without
// changing the save format.
class Variables
{
public:
    void SetInt(const std::string& name, int64_t value);
    void SetString(const std::string& name, const std::string& value);
    int64_t GetInt(const std::string& name, int64_t fallback = 0) const;
    std::string GetString(const std::string& name, const std::string& fallback = "") const;
    bool Has(const std::string& name) const;
    void Clear();

    struct Value
    {
        bool isString = false;
        int64_t number = 0;
        std::string text;
        bool operator==(const Value& other) const;
    };
    const std::map<std::string, Value>& All() const { return m_values; }
    bool operator==(const Variables& other) const { return m_values == other.m_values; }

private:
    std::map<std::string, Value> m_values;
};

// The game in progress: its own copy of the data files, and its variables.
struct World
{
    DataArchive data;
    Variables variables;
};

enum class SaveKind : uint8_t
{
    Manual = 0,
    Quick = 1,
    Auto = 2,
};

struct SaveInfo
{
    std::string path;
    std::string name;
    int64_t savedAt = 0;      // Unix time
    SaveKind kind = SaveKind::Manual;
    std::string summary;      // where and when in the game, for the save list
};

// A new game: the untouched original data, no variables.
void NewWorld(const DataArchive& original, World& world);

// Write 'world' to 'path' (the folder is created if needed).
bool SaveWorld(const std::string& path, const DataArchive& original, const World& world, const SaveInfo& info,
               std::string& error);

// Read a save into 'world'. Refuses saves made from different original files.
// On failure 'world' is unchanged.
bool LoadWorld(const std::string& path, const DataArchive& original, World& world, std::string& error);

// The INFO chunk of a save, without loading it.
bool ReadSaveInfo(const std::string& path, SaveInfo& info);

// Every save in a folder, newest first.
std::vector<SaveInfo> ListSaves(const std::string& folder);

// File names inside the saves folder.
std::string QuickSaveFile();          // "quicksave.sav"
std::string AutoSaveFile();           // "autosave.sav"
std::string SlotSaveFile(int slot);   // "slot01.sav", ...

} // namespace Starflight
