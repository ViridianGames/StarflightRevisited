#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "GameGlobals.h"

#include "raylib.h"
#include "rlgl.h"

using namespace std;

namespace
{
    // Where to look for the original files, relative to the working directory.
    constexpr const char* kDataPaths[] = {
        "Data/starflight",
        "Redist/Data/starflight",
        "../Redist/Data/starflight",
        "/mnt/ddrive/HeroicLibrary/Starflight/STARFLT/START",
    };
}

bool LoadStarflightData(std::string& status)
{
    if (g_starflightDataLoaded)
        return true;

    namespace fs = std::filesystem;
    status = "Could not load STARA.COM / STARB.COM (place them in Data/starflight/)";
    for (const char* path : kDataPaths)
    {
        if (!fs::exists(fs::path(path) / "STARA.COM") || !fs::exists(fs::path(path) / "STARB.COM"))
            continue;

        if (g_starflightData.LoadFromDirectory(path))
        {
            g_starflightDataLoaded = true;
            g_starflightDataFolder = path;
            status = std::string("Loaded ") + path;
            return true;
        }
        status = g_starflightData.LastError();
    }
    return false;
}

std::string SavesFolder()
{
    // ".../Data/starflight" -> ".../Saves"; anywhere else, "Saves" in the
    // working folder (Redist when the game runs).
    namespace fs = std::filesystem;
    const fs::path data(g_starflightDataFolder);
    if (data.filename() == "starflight" && data.parent_path().filename() == "Data")
        return (data.parent_path().parent_path() / "Saves").string();
    return "Saves";
}

bool StartNewGame(std::string& status)
{
    if (!LoadStarflightData(status))
        return false;
    Starflight::NewWorld(g_starflightData, g_world);
    g_gameInProgress = true;
    status = "New game";
    return true;
}

bool SaveGame(const std::string& file, Starflight::SaveKind kind, const std::string& name, std::string& status)
{
    if (!g_gameInProgress)
    {
        status = "No game in progress";
        return false;
    }
    Starflight::SaveInfo info;
    info.name = name;
    info.kind = kind;
    info.savedAt = static_cast<int64_t>(std::time(nullptr));
    info.summary = g_world.variables.GetString("save.summary");
    const std::string path = (std::filesystem::path(SavesFolder()) / file).string();
    if (!Starflight::SaveWorld(path, g_starflightData, g_world, info, status))
        return false;
    status = "Game saved";
    return true;
}

bool LoadGame(const std::string& file, std::string& status)
{
    if (!LoadStarflightData(status))
        return false;
    const std::string path = (std::filesystem::path(SavesFolder()) / file).string();
    if (!Starflight::LoadWorld(path, g_starflightData, g_world, status))
        return false;
    g_gameInProgress = true;
    status = "Game loaded";
    return true;
}

bool QuickSave(std::string& status)
{
    return SaveGame(Starflight::QuickSaveFile(), Starflight::SaveKind::Quick, "Quick save", status);
}

bool QuickLoad(std::string& status)
{
    return LoadGame(Starflight::QuickSaveFile(), status);
}

bool AutoSave(const std::string& reason, std::string& status)
{
    if (!g_autoSaveEnabled)
        return true;
    return SaveGame(Starflight::AutoSaveFile(), Starflight::SaveKind::Auto, "Autosave: " + reason, status);
}

bool LoadStarflightArt(std::string& status)
{
    if (g_starflightArtLoaded)
        return true;
    if (!LoadStarflightData(status))
        return false;
    if (!g_starflightArt.Build(g_starflightData))
    {
        status = g_starflightArt.LastError();
        return false;
    }
    g_starflightArtLoaded = true;
    return true;
}

namespace
{
    std::string OptionsFile()
    {
        return (std::filesystem::path(SavesFolder()).parent_path() / "options.cfg").string();
    }
}

void LoadOptions()
{
    std::ifstream in(OptionsFile());
    std::string line;
    while (std::getline(in, line))
    {
        const size_t equals = line.find('=');
        if (equals == std::string::npos)
            continue;
        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);
        if (key == "autosave")
            g_autoSaveEnabled = value != "0";
    }
}

void SaveOptions()
{
    std::ofstream out(OptionsFile(), std::ios::trunc);
    out << "autosave=" << (g_autoSaveEnabled ? 1 : 0) << "\n";
}

namespace
{
    // Where the original keeps each variable, and how wide it is. Two-byte
    // variables are unsigned unless marked; four-byte ones are Forth doubles
    // (high cell first) and signed.
    struct GameVariableDef
    {
        const char* name;
        int address;
        int bytes;
        bool isSigned;
    };
    constexpr GameVariableDef kGameVariables[] = {
        { "STARDATE", 0x5E74, 2, false }, // days since 1-1-4620
        { "?TV", 0x545F, 2, false },      // the ship has its terrain vehicle
        { "?EVAL", 0x5700, 2, false },    // evaluations waiting at Operations
        { "?RECALL", 0x5C48, 2, false },  // the ship was towed home
        { "WMSG", 0x5C53, 2, false },     // the mission is complete
        { "?>OP", 0x5CCE, 2, false },     // go straight to Operations' evaluations
        { "TOWFINE", 0x6116, 4, true },   // the towing charge (MU)
        { "PORTDAT", 0x5B12, 2, false },  // the stardate interest was last paid
        { "?REPAIR", 0x5B7D, 2, false },  // the ship needs repair
    };
}

int64_t GameVariable(const std::string& name)
{
    if (g_world.variables.Has(name))
        return g_world.variables.GetInt(name);
    for (const GameVariableDef& def : kGameVariables)
    {
        if (name != def.name)
            continue;
        const uint8_t* bytes = g_starflightData.ComData(def.address, def.bytes);
        if (!bytes)
            return 0;
        if (def.bytes == 4)
        {
            const uint32_t high = bytes[0] | (bytes[1] << 8);
            const uint32_t low = bytes[2] | (bytes[3] << 8);
            return static_cast<int32_t>((high << 16) | low);
        }
        const uint16_t word = static_cast<uint16_t>(bytes[0] | (bytes[1] << 8));
        return def.isSigned ? static_cast<int16_t>(word) : word;
    }
    return 0;
}

void SetGameVariable(const std::string& name, int64_t value)
{
    g_world.variables.SetInt(name, value);
}

int ClassIdByName(const std::string& name)
{
    const Starflight::DataArchive& data = g_world.data;
    for (int i = 0; i < static_cast<int>(data.Directory().size()); ++i)
    {
        if (data.ClassName(i) == name)
            return i;
    }
    return -1;
}

int FindInstanceOfClass(const std::string& className)
{
    const Starflight::DataArchive& data = g_world.data;
    const int classId = ClassIdByName(className);
    for (const Starflight::InstanceNode& node : data.Instances())
    {
        if (node.classId == classId)
            return node.offset;
    }
    return 0;
}

std::vector<int> ChildOffsets(int parentOffset)
{
    const Starflight::DataArchive& data = g_world.data;
    std::vector<int> offsets;
    for (int child : data.Children(data.InstanceIndex(parentOffset)))
        offsets.push_back(data.Instances()[static_cast<size_t>(child)].offset);
    return offsets;
}

int FindChild(int parentOffset, const std::string& className, int species)
{
    const Starflight::DataArchive& data = g_world.data;
    const int classId = ClassIdByName(className);
    for (int child : data.Children(data.InstanceIndex(parentOffset)))
    {
        const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(child)];
        if (node.classId == classId && (species < 0 || node.species == species))
            return node.offset;
    }
    return 0;
}

int ReadWord(const uint8_t* bytes)
{
    return bytes[0] | (bytes[1] << 8);
}

void WriteWord(uint8_t* bytes, int value)
{
    bytes[0] = static_cast<uint8_t>(value & 0xFF);
    bytes[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
}

int64_t ReadDouble(const uint8_t* bytes)
{
    const uint32_t high = static_cast<uint32_t>(ReadWord(bytes));
    const uint32_t low = static_cast<uint32_t>(ReadWord(bytes + 2));
    return static_cast<int32_t>((high << 16) | low);
}

void WriteDouble(uint8_t* bytes, int64_t value)
{
    const uint32_t bits = static_cast<uint32_t>(static_cast<int32_t>(value));
    WriteWord(bytes, static_cast<int>(bits >> 16));
    WriteWord(bytes + 2, static_cast<int>(bits & 0xFFFF));
}

void DrawArtText(const Starflight::Font& font, const std::string& text, Vector2 position, float pixelW,
                 float pixelH, Color color)
{
    float x = position.x;
    for (char c : text)
    {
        const Starflight::Glyph* glyph = font.Find(c);
        if (!glyph)
            continue;
        for (int y = 0; y < font.height; ++y)
        {
            for (int gx = 0; gx < glyph->width; ++gx)
            {
                if (glyph->bits[static_cast<size_t>(y * glyph->width + gx)])
                    DrawRectangleV(Vector2{ x + gx * pixelW, position.y + y * pixelH }, Vector2{ pixelW, pixelH }, color);
            }
        }
        x += glyph->advance * pixelW;
    }
}

float ArtTextWidth(const Starflight::Font& font, const std::string& text, float pixelW)
{
    float width = 0.0f;
    for (char c : text)
    {
        const Starflight::Glyph* glyph = font.Find(c);
        if (glyph)
            width += glyph->advance * pixelW;
    }
    return width;
}

Texture2D PictureToTexture(const Starflight::Picture& picture)
{
    Image image = GenImageColor(picture.width, picture.height, BLANK);
    for (int y = 0; y < picture.height; ++y)
    {
        for (int x = 0; x < picture.width; ++x)
        {
            const int color = picture.At(x, y);
            if (color == Starflight::kTransparent)
                continue;
            uint8_t r = 0;
            uint8_t g = 0;
            uint8_t b = 0;
            Starflight::DataArchive::EgaIndexToRgb(color, r, g, b);
            ImageDrawPixel(&image, x, y, Color{ r, g, b, 255 });
        }
    }
    Texture2D texture = LoadTextureFromImage(image);
    SetTextureFilter(texture, TEXTURE_FILTER_POINT);
    UnloadImage(image);
    return texture;
}

namespace
{
    void PreparePixelFont(Font& font)
    {
        if (font.texture.id == 0)
        {
            return;
        }

        SetTextureFilter(font.texture, TEXTURE_FILTER_POINT);
    }

    void DrawGameText(Font& font, const char* text, Vector2 position, float fontSize, int spacing, Color color)
    {
        rlDrawRenderBatchActive();
        SetTextureFilter(font.texture, TEXTURE_FILTER_POINT);
        DrawTextEx(font, text, position, fontSize, spacing, color);
    }
}

void InitGameFonts()
{
    g_font = make_shared<Font>(LoadFontEx("Fonts/softsquare.ttf", FONT_TEXTURE_LOAD_SIZE, nullptr, 0));
    PreparePixelFont(*g_font);

    g_smallFont = make_shared<Font>(LoadFontEx("Fonts/littleleague.ttf", SMALL_FONT_TEXTURE_LOAD_SIZE, nullptr, 0));
    PreparePixelFont(*g_smallFont);
}

void ShutdownGameFonts()
{
    if (g_font)
    {
        UnloadFont(*g_font);
        g_font.reset();
    }

    if (g_smallFont)
    {
        UnloadFont(*g_smallFont);
        g_smallFont.reset();
    }
}

void DrawOutlinedText(std::shared_ptr<Font> font, const std::string& text, Vector2 position, float fontSize, int spacing, Color color)
{
	if (!font)
	{
		return;
	}

	const int x = static_cast<int>(floorf(position.x + 0.5f));
	const int y = static_cast<int>(floorf(position.y + 0.5f));
	const Color outline = Color{ 0, 0, 0, color.a };

	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x - 1), static_cast<float>(y) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x + 1), static_cast<float>(y) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x), static_cast<float>(y - 1) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x), static_cast<float>(y + 1) }, fontSize, spacing, outline);
	DrawGameText(*font, text.c_str(), Vector2{ static_cast<float>(x), static_cast<float>(y) }, fontSize, spacing, color);
}

void DrawParagraph(std::shared_ptr<Font> font, const std::string& text, Vector2 position, float maxwidth, float fontSize, int spacing, Color color, bool outlined)
{
	std::istringstream iss(text);
	std::string word;
	std::vector<std::string> lines;
	float lineWidth = 0;

	string rawline;
	string line;
	while (getline(iss, rawline))
	{
		std::stringstream lineStream(rawline);
		while (lineStream >> word)
		{
			int currentLineWidth = MeasureTextEx(*font, (line + word).c_str(), fontSize, spacing).x;
			if (currentLineWidth > maxwidth)
			{
				lines.push_back(line);
				line.clear();
				line += word + " ";
			}
			else
			{
				line += word + " ";
			}
		}

		lines.push_back(line);

		line.clear();
	}

	auto it = lines.begin();
	float y = position.y;
	while (it != lines.end())
	{
		if (outlined)
		{
			DrawOutlinedText(font, (*it).c_str(), Vector2{ position.x, y }, fontSize, spacing, color);
		}
		else
		{
			DrawTextEx(*font, (*it).c_str(), Vector2{ position.x, y }, fontSize, spacing, color);
		}
		y += fontSize * 1.2f;
		++it;
	}
}
