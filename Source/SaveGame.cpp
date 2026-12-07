#include "SaveGame.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace Starflight {

namespace
{
    constexpr char kMagic[8] = { 'S', 'F', 'R', 'S', 'A', 'V', 'E', '1' };
    constexpr uint16_t kInfoVersion = 1;
    constexpr int kBlockSize = 1024;

    uint32_t Crc32(const std::vector<uint8_t>& bytes)
    {
        static const std::array<uint32_t, 256> table = []
        {
            std::array<uint32_t, 256> t{};
            for (uint32_t i = 0; i < 256; ++i)
            {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k)
                    c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                t[i] = c;
            }
            return t;
        }();
        uint32_t crc = 0xFFFFFFFFu;
        for (uint8_t b : bytes)
            crc = table[(crc ^ b) & 0xFF] ^ (crc >> 8);
        return crc ^ 0xFFFFFFFFu;
    }

    class Writer
    {
    public:
        void U8(uint8_t v) { m_bytes.push_back(v); }
        void U16(uint16_t v)
        {
            U8(static_cast<uint8_t>(v));
            U8(static_cast<uint8_t>(v >> 8));
        }
        void U32(uint32_t v)
        {
            U16(static_cast<uint16_t>(v));
            U16(static_cast<uint16_t>(v >> 16));
        }
        void I64(int64_t v)
        {
            U32(static_cast<uint32_t>(static_cast<uint64_t>(v)));
            U32(static_cast<uint32_t>(static_cast<uint64_t>(v) >> 32));
        }
        void Bytes(const uint8_t* data, size_t size) { m_bytes.insert(m_bytes.end(), data, data + size); }
        void String(const std::string& s)
        {
            const size_t size = std::min<size_t>(s.size(), 0xFFFF);
            U16(static_cast<uint16_t>(size));
            Bytes(reinterpret_cast<const uint8_t*>(s.data()), size);
        }
        void Chunk(const char id[4], const Writer& body)
        {
            Bytes(reinterpret_cast<const uint8_t*>(id), 4);
            U32(static_cast<uint32_t>(body.m_bytes.size()));
            Bytes(body.m_bytes.data(), body.m_bytes.size());
        }
        const std::vector<uint8_t>& Data() const { return m_bytes; }

    private:
        std::vector<uint8_t> m_bytes;
    };

    class Reader
    {
    public:
        Reader(const uint8_t* data, size_t size) : m_data(data), m_size(size) {}

        bool Ok() const { return m_ok; }
        size_t Left() const { return m_ok ? m_size - m_at : 0; }
        uint8_t U8()
        {
            if (!Need(1))
                return 0;
            return m_data[m_at++];
        }
        uint16_t U16()
        {
            const uint16_t low = U8();
            return static_cast<uint16_t>(low | (U8() << 8));
        }
        uint32_t U32()
        {
            const uint32_t low = U16();
            return low | (static_cast<uint32_t>(U16()) << 16);
        }
        int64_t I64()
        {
            const uint64_t low = U32();
            return static_cast<int64_t>(low | (static_cast<uint64_t>(U32()) << 32));
        }
        const uint8_t* Bytes(size_t size)
        {
            if (!Need(size))
                return nullptr;
            const uint8_t* at = m_data + m_at;
            m_at += size;
            return at;
        }
        std::string String()
        {
            const uint16_t size = U16();
            const uint8_t* at = Bytes(size);
            return at ? std::string(reinterpret_cast<const char*>(at), size) : std::string();
        }

    private:
        bool Need(size_t size)
        {
            if (!m_ok || m_size - m_at < size)
                m_ok = false;
            return m_ok;
        }

        const uint8_t* m_data;
        size_t m_size;
        size_t m_at = 0;
        bool m_ok = true;
    };

    // The blocks of 'live' that differ from 'original'.
    Writer ChangedBlocks(const std::vector<uint8_t>& original, const std::vector<uint8_t>& live)
    {
        Writer body;
        std::vector<uint32_t> changed;
        const size_t size = std::min(original.size(), live.size());
        for (size_t at = 0; at < size; at += kBlockSize)
        {
            const size_t length = std::min<size_t>(kBlockSize, size - at);
            if (std::memcmp(original.data() + at, live.data() + at, length) != 0)
                changed.push_back(static_cast<uint32_t>(at / kBlockSize));
        }
        body.U32(static_cast<uint32_t>(changed.size()));
        for (uint32_t block : changed)
        {
            const size_t at = static_cast<size_t>(block) * kBlockSize;
            const size_t length = std::min<size_t>(kBlockSize, size - at);
            body.U32(block);
            body.Bytes(live.data() + at, length);
            for (size_t pad = length; pad < kBlockSize; ++pad)
                body.U8(0);
        }
        return body;
    }

    bool ApplyBlocks(Reader& chunk, std::vector<uint8_t>& target)
    {
        const uint32_t count = chunk.U32();
        for (uint32_t i = 0; i < count && chunk.Ok(); ++i)
        {
            const size_t at = static_cast<size_t>(chunk.U32()) * kBlockSize;
            const uint8_t* bytes = chunk.Bytes(kBlockSize);
            if (!bytes || at >= target.size())
                return false;
            std::memcpy(target.data() + at, bytes, std::min<size_t>(kBlockSize, target.size() - at));
        }
        return chunk.Ok();
    }

    bool ReadFileBytes(const std::string& path, std::vector<uint8_t>& out)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return true;
    }

    // Calls 'visit' with each chunk's id and contents; false if the file is
    // not a save or a chunk runs past the end.
    template <typename Visit>
    bool ForEachChunk(const std::vector<uint8_t>& file, Visit visit)
    {
        if (file.size() < sizeof(kMagic) || std::memcmp(file.data(), kMagic, sizeof(kMagic)) != 0)
            return false;
        Reader reader(file.data() + sizeof(kMagic), file.size() - sizeof(kMagic));
        while (reader.Left() > 0)
        {
            const uint8_t* id = reader.Bytes(4);
            const uint32_t size = reader.U32();
            const uint8_t* body = reader.Bytes(size);
            if (!id || !body)
                return false;
            Reader chunk(body, size);
            if (!visit(std::string(reinterpret_cast<const char*>(id), 4), chunk))
                return false;
        }
        return true;
    }

    bool ParseInfo(Reader& chunk, SaveInfo& info)
    {
        chunk.U16(); // info version; later versions only add fields at the end
        info.name = chunk.String();
        info.savedAt = chunk.I64();
        info.kind = static_cast<SaveKind>(chunk.U8());
        info.summary = chunk.String();
        return chunk.Ok();
    }
}

bool Variables::Value::operator==(const Value& other) const
{
    return isString == other.isString && number == other.number && text == other.text;
}

void Variables::SetInt(const std::string& name, int64_t value)
{
    Value v;
    v.number = value;
    m_values[name] = v;
}

void Variables::SetString(const std::string& name, const std::string& value)
{
    Value v;
    v.isString = true;
    v.text = value;
    m_values[name] = v;
}

int64_t Variables::GetInt(const std::string& name, int64_t fallback) const
{
    const auto it = m_values.find(name);
    return (it == m_values.end() || it->second.isString) ? fallback : it->second.number;
}

std::string Variables::GetString(const std::string& name, const std::string& fallback) const
{
    const auto it = m_values.find(name);
    return (it == m_values.end() || !it->second.isString) ? fallback : it->second.text;
}

bool Variables::Has(const std::string& name) const
{
    return m_values.count(name) != 0;
}

void Variables::Clear()
{
    m_values.clear();
}

void NewWorld(const DataArchive& original, World& world)
{
    world.data = original;
    world.variables.Clear();
}

bool SaveWorld(const std::string& path, const DataArchive& original, const World& world, const SaveInfo& info,
               std::string& error)
{
    Writer file;
    file.Bytes(reinterpret_cast<const uint8_t*>(kMagic), sizeof(kMagic));

    Writer infoChunk;
    infoChunk.U16(kInfoVersion);
    infoChunk.String(info.name);
    infoChunk.I64(info.savedAt);
    infoChunk.U8(static_cast<uint8_t>(info.kind));
    infoChunk.String(info.summary);
    file.Chunk("INFO", infoChunk);

    Writer origChunk;
    origChunk.U32(Crc32(original.StaraData()));
    origChunk.U32(Crc32(original.StarbData()));
    file.Chunk("ORIG", origChunk);

    file.Chunk("BLKA", ChangedBlocks(original.StaraData(), world.data.StaraData()));
    file.Chunk("BLKB", ChangedBlocks(original.StarbData(), world.data.StarbData()));

    Writer varsChunk;
    varsChunk.U32(static_cast<uint32_t>(world.variables.All().size()));
    for (const auto& entry : world.variables.All())
    {
        varsChunk.String(entry.first);
        varsChunk.U8(entry.second.isString ? 1 : 0);
        if (entry.second.isString)
            varsChunk.String(entry.second.text);
        else
            varsChunk.I64(entry.second.number);
    }
    file.Chunk("VARS", varsChunk);

    // Write a temporary file and rename it over the save, so a failed write
    // never leaves half a save behind.
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(path);
    if (target.has_parent_path())
        fs::create_directories(target.parent_path(), ec);
    const fs::path temp = target.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            error = "Cannot write " + temp.string();
            return false;
        }
        out.write(reinterpret_cast<const char*>(file.Data().data()), static_cast<std::streamsize>(file.Data().size()));
        if (!out)
        {
            error = "Cannot write " + temp.string();
            return false;
        }
    }
    fs::rename(temp, target, ec);
    if (ec)
    {
        error = "Cannot replace " + path + ": " + ec.message();
        return false;
    }
    return true;
}

bool LoadWorld(const std::string& path, const DataArchive& original, World& world, std::string& error)
{
    std::vector<uint8_t> file;
    if (!ReadFileBytes(path, file))
    {
        error = "Cannot read " + path;
        return false;
    }

    World loaded;
    NewWorld(original, loaded);
    bool sameOriginals = false;
    const bool ok = ForEachChunk(file, [&](const std::string& id, Reader& chunk)
    {
        if (id == "ORIG")
        {
            const uint32_t stara = chunk.U32();
            const uint32_t starb = chunk.U32();
            sameOriginals = stara == Crc32(original.StaraData()) && starb == Crc32(original.StarbData());
            return chunk.Ok();
        }
        if (id == "BLKA")
            return ApplyBlocks(chunk, loaded.data.MutableStara());
        if (id == "BLKB")
            return ApplyBlocks(chunk, loaded.data.MutableStarb());
        if (id == "VARS")
        {
            const uint32_t count = chunk.U32();
            for (uint32_t i = 0; i < count && chunk.Ok(); ++i)
            {
                const std::string name = chunk.String();
                if (chunk.U8() != 0)
                    loaded.variables.SetString(name, chunk.String());
                else
                    loaded.variables.SetInt(name, chunk.I64());
            }
            return chunk.Ok();
        }
        return true; // INFO, or a chunk from a later version
    });

    if (!ok)
    {
        error = path + " is not a save, or is damaged";
        return false;
    }
    if (!sameOriginals)
    {
        error = path + " was made from different STARA.COM / STARB.COM files";
        return false;
    }
    if (!loaded.data.Reparse())
    {
        error = path + ": " + loaded.data.LastError();
        return false;
    }
    world = std::move(loaded);
    return true;
}

bool ReadSaveInfo(const std::string& path, SaveInfo& info)
{
    std::vector<uint8_t> file;
    if (!ReadFileBytes(path, file))
        return false;
    bool found = false;
    const bool ok = ForEachChunk(file, [&](const std::string& id, Reader& chunk)
    {
        if (id == "INFO")
            found = ParseInfo(chunk, info);
        return true;
    });
    info.path = path;
    return ok && found;
}

std::vector<SaveInfo> ListSaves(const std::string& folder)
{
    namespace fs = std::filesystem;
    std::vector<SaveInfo> saves;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(folder, ec))
    {
        if (!entry.is_regular_file() || entry.path().extension() != ".sav")
            continue;
        SaveInfo info;
        if (ReadSaveInfo(entry.path().string(), info))
            saves.push_back(info);
    }
    std::sort(saves.begin(), saves.end(), [](const SaveInfo& a, const SaveInfo& b) { return a.savedAt > b.savedAt; });
    return saves;
}

std::string QuickSaveFile()
{
    return "quicksave.sav";
}

std::string AutoSaveFile()
{
    return "autosave.sav";
}

std::string SlotSaveFile(int slot)
{
    char name[32];
    std::snprintf(name, sizeof(name), "slot%02d.sav", slot);
    return name;
}

} // namespace Starflight
