// Decode Starflight's pictures, icons and fonts from STARA/STARB.
//
//   dump_art <data dir>              list every picture with its size
//   dump_art <data dir> --ppm <dir>  also write each one as a PPM image, with
//                                    pixels doubled across (the game's 2:1 aspect)
//                                    and transparent pixels in dark purple

#include "../StarflightArt.h"
#include "../StarflightData.h"

#include <cstdio>
#include <cstring>
#include <string>

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: %s <data dir> [--ppm <out dir>]\n", argv[0]);
        return 1;
    }

    Starflight::DataArchive archive;
    if (!archive.LoadFromDirectory(argv[1]))
    {
        std::fprintf(stderr, "Error: %s\n", archive.LastError().c_str());
        return 1;
    }
    Starflight::ArtLibrary art;
    if (!art.Build(archive))
    {
        std::fprintf(stderr, "Error: %s\n", art.LastError().c_str());
        return 1;
    }

    const char* ppmDir = (argc > 3 && std::strcmp(argv[2], "--ppm") == 0) ? argv[3] : nullptr;
    for (const auto& item : art.Items())
    {
        std::printf("%-16s %-24s %3d x %3d\n", item.group.c_str(), item.name.c_str(), item.picture.width,
                    item.picture.height);
        if (!ppmDir)
            continue;

        std::string fileName = item.name;
        for (char& c : fileName)
        {
            if (c == ' ' || c == ':' || c == '(' || c == ')')
                c = '_';
        }
        const std::string path = std::string(ppmDir) + "/" + fileName + ".ppm";
        FILE* out = std::fopen(path.c_str(), "wb");
        if (!out)
        {
            std::fprintf(stderr, "Error: cannot write %s\n", path.c_str());
            return 1;
        }
        const auto& picture = item.picture;
        std::fprintf(out, "P6\n%d %d\n255\n", picture.width * 2, picture.height);
        for (int y = 0; y < picture.height; ++y)
        {
            for (int x = 0; x < picture.width * 2; ++x)
            {
                const int color = picture.At(x / 2, y);
                uint8_t rgb[3] = { 40, 0, 40 };
                if (color != Starflight::kTransparent)
                    Starflight::DataArchive::EgaIndexToRgb(color, rgb[0], rgb[1], rgb[2]);
                std::fwrite(rgb, 1, 3, out);
            }
        }
        std::fclose(out);
    }
    return 0;
}
