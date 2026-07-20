// Standalone tool: parse STARA/STARB, list the galaxy catalog, optionally
// generate mercator heightmaps and write PPM previews.
//
// Usage:
//   dump_planets <STARA/STARB dir> [--ppm outdir] [--limit N]
//
// Defaults to the GOG/Heroic Starflight START folder if no path is given.

#include "../PlanetGenerator.h"
#include "../StarflightData.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

static void WritePpm(const std::string& path, const std::vector<int8_t>& map, int w, int h,
                     const uint8_t* palette)
{
    FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp)
        return;
    // Height greyscale on top, original EGA/CMAP colors below (extractplanets layout).
    std::fprintf(fp, "P3\n%d %d\n255\n", w, h * 2);
    for (int j = h - 1; j >= 0; --j) {
        for (int i = 0; i < w; ++i) {
            int c = static_cast<int>(map[static_cast<size_t>(j * w + i)]) + 128;
            std::fprintf(fp, "%d %d %d ", c, c, c);
        }
        std::fprintf(fp, "\n");
    }
    for (int j = h - 1; j >= 0; --j) {
        for (int i = 0; i < w; ++i) {
            const int8_t hgt = map[static_cast<size_t>(j * w + i)];
            int r, g, b;
            if (palette) {
                const int ega = Starflight::DataArchive::HeightToEgaIndex(hgt, palette);
                uint8_t rr, gg, bb;
                Starflight::DataArchive::EgaIndexToRgb(ega, rr, gg, bb);
                r = rr; g = gg; b = bb;
            } else {
                r = g = b = std::clamp(static_cast<int>(hgt) + 128, 0, 255);
            }
            std::fprintf(fp, "%d %d %d ", r, g, b);
        }
        std::fprintf(fp, "\n");
    }
    std::fclose(fp);
}

int main(int argc, char** argv)
{
    std::string dataDir = "/mnt/ddrive/HeroicLibrary/Starflight/STARFLT/START";
    std::string ppmDir;
    int limit = -1;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--ppm" && i + 1 < argc) {
            ppmDir = argv[++i];
        } else if (a == "--limit" && i + 1 < argc) {
            limit = std::atoi(argv[++i]);
        } else if (a[0] != '-') {
            dataDir = a;
        }
    }

    Starflight::DataArchive archive;
    if (!archive.LoadFromDirectory(dataDir)) {
        std::fprintf(stderr, "Error: %s\n", archive.LastError().c_str());
        return 1;
    }

    const auto& systems = archive.Starsystems();
    const auto& planets = archive.Planets();
    const auto& types = archive.PlanetTypes();

    std::printf("Loaded STARA/STARB from %s\n", dataDir.c_str());
    std::printf("  Directory entries : %zu\n", archive.Directory().size());
    std::printf("  Instance nodes    : %zu\n", archive.Instances().size());
    std::printf("  Planet types      : %zu\n", types.size());
    std::printf("  Starsystems       : %zu\n", systems.size());
    std::printf("  Planets           : %zu\n", planets.size());
    std::printf("  Earth map cells   : %zu\n", archive.EarthMap().size());

    // Spot-check Sol (x=215,y=86) — first system in original catalog.
    std::printf("\nFirst 8 starsystems:\n");
    for (size_t i = 0; i < systems.size() && i < 8; ++i) {
        const auto& s = systems[i];
        std::printf("  sys 0x%04x species=%d x=%3d y=%3d planets=%d orbitmask=0x%02x flare=%d\n",
                    s.instanceOffset, s.species, s.x, s.y, s.nplanets, s.orbitMask, s.flareDate);
    }

    std::printf("\nFirst 12 planets:\n");
    for (size_t i = 0; i < planets.size() && i < 12; ++i) {
        const auto& p = planets[i];
        std::printf("  planet 0x%04x sys=0x%04x sp=%2d x=%3d y=%3d orbit=%d seed=0x%04x\n",
                    p.instanceOffset, p.starsystemOffset, p.species, p.x, p.y, p.orbit, p.seed);
    }

    // Find Earth (species 18) — Sol III
    for (const auto& p : planets) {
        if (p.species == 18) {
            std::printf("\nEarth: x=%d y=%d orbit=%d seed=0x%04x (instance 0x%04x)\n",
                        p.x, p.y, p.orbit, p.seed, p.instanceOffset);
            break;
        }
    }

    if (!ppmDir.empty()) {
        fs::create_directories(ppmDir);
        Starflight::PlanetGenerator gen;
        int count = 0;
        for (const auto& p : planets) {
            if (limit >= 0 && count >= limit)
                break;

            auto map = gen.GenerateMercator(p.seed);
            if (p.species == 18)
                gen.ApplyEarthMap(map, archive.EarthMap());

            char name[128];
            std::snprintf(name, sizeof(name), "planet_%d_%d_%d.ppm", p.x, p.y, p.orbit);
            WritePpm((fs::path(ppmDir) / name).string(), map,
                     Starflight::kMercatorWidth, Starflight::kMercatorHeight,
                     archive.ColorMapForSpecies(p.species));
            ++count;
        }
        std::printf("\nWrote %d planet PPM(s) to %s\n", count, ppmDir.c_str());
    }

    // Emit a compact catalog CSV for further tooling.
    const std::string csvPath = (fs::path(dataDir) / ".." / "planets_catalog.csv").lexically_normal().string();
    // Prefer writing next to CWD if data dir is read-only.
    const char* outCsv = "planets_catalog.csv";
    FILE* csv = std::fopen(outCsv, "w");
    if (csv) {
        std::fprintf(csv, "instance,starsystem,x,y,orbit,species,seed\n");
        for (const auto& p : planets) {
            std::fprintf(csv, "0x%04x,0x%04x,%d,%d,%d,%d,0x%04x\n",
                         p.instanceOffset, p.starsystemOffset, p.x, p.y, p.orbit, p.species, p.seed);
        }
        std::fclose(csv);
        std::printf("Wrote %s (%zu planets)\n", outCsv, planets.size());
    }

    (void)csvPath;
    return 0;
}
