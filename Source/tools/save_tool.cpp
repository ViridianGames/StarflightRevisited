// Check and inspect saved games.
//
//   save_tool <data dir> --selftest      save and reload a changed world, check
//                                        it comes back identical
//   save_tool <data dir> --info <file>   what a save holds: its INFO, the blocks
//                                        it changes, the instances in those
//                                        blocks and its variables

#include "../SaveGame.h"
#include "../StarflightData.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <set>
#include <string>

namespace
{
    int Fail(const char* what)
    {
        std::printf("FAIL: %s\n", what);
        return 2;
    }

    int SelfTest(const Starflight::DataArchive& original)
    {
        namespace fs = std::filesystem;
        const std::string folder = (fs::temp_directory_path() / "sfr_save_selftest").string();
        const std::string path = folder + "/" + Starflight::SlotSaveFile(1);

        Starflight::World world;
        Starflight::NewWorld(original, world);

        // Change the world the way play would: the bank balance in STARB, an
        // element's value in its STARB record, and some variables.
        const Starflight::DirEntry* bank = original.FindDir("BANK");
        int bankOffset = -1;
        for (const auto& node : world.data.Instances())
        {
            if (bank && node.classId == bank->idx)
                bankOffset = node.offset;
        }
        if (bankOffset < 0)
            return Fail("no BANK instance");
        world.data.MutableStarb()[static_cast<size_t>(bankOffset + 0x0e)] = 0x34; // MASTERBALANCE low byte
        const Starflight::DirEntry* element = original.FindDir("ELEMENT");
        const uint8_t* record = world.data.RecordBytes(element->idx, 1);
        const size_t recordOffset = static_cast<size_t>(record - world.data.StarbData().data());
        world.data.MutableStarb()[recordOffset + 0x10] ^= 0x55;  // ELEM-VAL
        world.data.MutableStara()[100000] ^= 0xFF;                // somewhere in STARA
        world.variables.SetInt("stardate", 4620);
        world.variables.SetString("ship.name", "ISS NOAH");

        Starflight::SaveInfo info;
        info.name = "Self test";
        info.savedAt = static_cast<int64_t>(std::time(nullptr));
        info.kind = Starflight::SaveKind::Manual;
        info.summary = "Arth, starport";
        std::string error;
        if (!Starflight::SaveWorld(path, original, world, info, error))
            return Fail(error.c_str());

        Starflight::World loaded;
        Starflight::NewWorld(original, loaded);
        if (!Starflight::LoadWorld(path, original, loaded, error))
            return Fail(error.c_str());
        if (loaded.data.StaraData() != world.data.StaraData())
            return Fail("STARA differs after loading");
        if (loaded.data.StarbData() != world.data.StarbData())
            return Fail("STARB differs after loading");
        if (!(loaded.variables == world.variables))
            return Fail("variables differ after loading");
        if (loaded.data.Instances().size() != original.Instances().size())
            return Fail("object tree differs after loading");

        Starflight::SaveInfo readBack;
        if (!Starflight::ReadSaveInfo(path, readBack) || readBack.name != info.name || readBack.summary != info.summary
            || readBack.savedAt != info.savedAt || readBack.kind != info.kind)
            return Fail("INFO differs after loading");
        if (Starflight::ListSaves(folder).size() != 1)
            return Fail("save list");

        // A new game must not see the changes: the originals stay untouched.
        Starflight::World fresh;
        Starflight::NewWorld(original, fresh);
        if (fresh.data.StarbData()[static_cast<size_t>(bankOffset + 0x0e)] == 0x34)
            return Fail("original data changed");

        // A damaged save is refused and leaves the world as it was.
        std::FILE* f = std::fopen(path.c_str(), "r+b");
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fseek(f, size - 3, SEEK_SET);
        std::fputc(0, f);
        std::fclose(f);
        std::filesystem::resize_file(path, static_cast<uintmax_t>(size - 2));
        if (Starflight::LoadWorld(path, original, fresh, error))
            return Fail("damaged save loaded");
        if (fresh.data.StarbData() != original.StarbData())
            return Fail("failed load changed the world");

        std::printf("save size %ld bytes\nPASS\n", size);
        std::filesystem::remove_all(folder);
        return 0;
    }

    int Info(const Starflight::DataArchive& original, const char* path)
    {
        Starflight::SaveInfo info;
        if (!Starflight::ReadSaveInfo(path, info))
            return Fail("not a save");
        const std::time_t when = static_cast<std::time_t>(info.savedAt);
        char date[64];
        std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", std::localtime(&when));
        static const char* kinds[] = { "manual", "quick", "auto" };
        std::printf("name     %s\nsaved    %s\nkind     %s\nsummary  %s\n", info.name.c_str(), date,
                    kinds[static_cast<int>(info.kind) % 3], info.summary.c_str());

        Starflight::World world;
        std::string error;
        if (!Starflight::LoadWorld(path, original, world, error))
            return Fail(error.c_str());

        // Changed blocks, and in STARB the instances with changed bytes.
        auto changedBlocks = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
        {
            int count = 0;
            for (size_t at = 0; at < a.size(); at += 1024)
                count += std::memcmp(a.data() + at, b.data() + at, std::min<size_t>(1024, a.size() - at)) != 0;
            return count;
        };
        std::printf("STARA blocks changed: %d\nSTARB blocks changed: %d\n",
                    changedBlocks(original.StaraData(), world.data.StaraData()),
                    changedBlocks(original.StarbData(), world.data.StarbData()));
        for (const auto& node : world.data.Instances())
        {
            const int size = world.data.InstanceSize(node);
            if (std::memcmp(original.StarbData().data() + node.offset, world.data.StarbData().data() + node.offset,
                            static_cast<size_t>(size)) != 0)
                std::printf("  changed: %s @0x%05x\n", world.data.ClassName(node.classId).c_str(), node.offset);
        }
        std::printf("variables: %zu\n", world.variables.All().size());
        for (const auto& entry : world.variables.All())
        {
            if (entry.second.isString)
                std::printf("  %s = \"%s\"\n", entry.first.c_str(), entry.second.text.c_str());
            else
                std::printf("  %s = %lld\n", entry.first.c_str(), static_cast<long long>(entry.second.number));
        }
        return 0;
    }
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: %s <data dir> --selftest | --info <save file>\n", argv[0]);
        return 1;
    }
    Starflight::DataArchive original;
    if (!original.LoadFromDirectory(argv[1]))
    {
        std::fprintf(stderr, "Error: %s\n", original.LastError().c_str());
        return 1;
    }
    if (std::strcmp(argv[2], "--selftest") == 0)
        return SelfTest(original);
    if (std::strcmp(argv[2], "--info") == 0 && argc > 3)
        return Info(original, argv[3]);
    std::fprintf(stderr, "usage: %s <data dir> --selftest | --info <save file>\n", argv[0]);
    return 1;
}
