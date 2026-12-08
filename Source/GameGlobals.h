#ifndef _GAMEGLOBALS_H_
#define _GAMEGLOBALS_H_

#include "ObjectTreeState.h"
#include "PlanetScanState.h"
#include "StarflightArt.h"
#include "SaveGame.h"
#include "StarflightData.h"
#include "TitleState.h"
#include "raylib.h"
#include "../Geist/Source/RNG.h"

#include <memory>
#include <string>
#include <vector>

enum GameStates
{
    STATE_TITLESTATE = 0,
    STATE_PLANETSCANSTATE,
    STATE_OBJECTTREESTATE,
    STATE_ARTSTATE,
    STATE_WARNINGSTATE,
    STATE_MAINMENUSTATE,
    STATE_STARPORTSTATE,
    STATE_OPERATIONSSTATE,
    STATE_BANKSTATE,
    STATE_PERSONNELSTATE,
    STATE_CREWASSIGNMENTSTATE,
    STATE_TRADEDEPOTSTATE,
    STATE_SHIPCONFIGSTATE,
    STATE_PREFLIGHTSTATE,
    STATE_LASTSTATE
};

inline float g_drawScale = 1.0f;

inline std::unique_ptr<RNG> g_vitalRNG;
inline std::unique_ptr<RNG> g_nonVitalRNG;

inline std::shared_ptr<Font> g_font;
inline std::shared_ptr<Font> g_smallFont;

// These are pixel fonts. raylib rasterizes each one cleanly only at certain
// sizes (softsquare 9, 18, 27, 36; littleleague 7, 14), so load each at the size
// it is drawn at. Loading larger and shrinking it drops pixel columns.
inline float g_fontDrawSize = 9.0f;
inline float g_smallFontDrawSize = 7.0f;
constexpr int FONT_TEXTURE_LOAD_SIZE = 9;       // softsquare
constexpr int SMALL_FONT_TEXTURE_LOAD_SIZE = 7; // littleleague

// The original game's data (STARA/STARB), loaded once and shared by every state.
inline Starflight::DataArchive g_starflightData;
inline bool g_starflightDataLoaded = false;

// Loads the data on first use. On failure, status says why.
bool LoadStarflightData(std::string& status);
inline std::string g_starflightDataFolder; // where the data was found

// The game in progress. g_starflightData stays the untouched original data;
// the game changes only g_world, which starts as a copy of it.
inline Starflight::World g_world;
inline bool g_gameInProgress = false;
inline bool g_autoSaveEnabled = true; // save on takeoff and landing

// Saves live in Redist/Saves, next to the Data folder.
std::string SavesFolder();
bool StartNewGame(std::string& status);
// 'file' is a name inside the saves folder, e.g. Starflight::SlotSaveFile(3).
bool SaveGame(const std::string& file, Starflight::SaveKind kind, const std::string& name, std::string& status);
bool LoadGame(const std::string& file, std::string& status);
bool QuickSave(std::string& status);  // F5
bool QuickLoad(std::string& status);  // F9
// Saves to the autosave if autosaving is on; 'reason' names the moment
// ("Takeoff", "Landing"). Does nothing, successfully, if it is off.
bool AutoSave(const std::string& reason, std::string& status);

// The original game's own variables (STARDATE, ?TV and so on), by their
// original names. A new game starts them at the values in the player's
// STARFLT.COM; the game in progress keeps them in g_world.variables.
int64_t GameVariable(const std::string& name);
void SetGameVariable(const std::string& name, int64_t value);

// Object tree helpers for the game in progress (g_world.data).
// The class number of a class by its DIRECTORY name ("BANK", "CREWMEMBER"), -1 if none.
int ClassIdByName(const std::string& name);
// The first instance of a class, in tree order (the original keeps such
// singletons in variables: *BANK, *SHIP ...). STARB offset, 0 if none.
int FindInstanceOfClass(const std::string& className);
// The first child of 'parentOffset' of a class (and species, unless -1); 0 if none.
int FindChild(int parentOffset, const std::string& className, int species = -1);
// The children of an instance, as STARB offsets, in order.
std::vector<int> ChildOffsets(int parentOffset);
// Little-endian words and Forth doubles (high cell first) in instance data.
int ReadWord(const uint8_t* bytes);
void WriteWord(uint8_t* bytes, int value);
int64_t ReadDouble(const uint8_t* bytes);
void WriteDouble(uint8_t* bytes, int64_t value);

// The original's pictures, icons and fonts, decoded on first use (loads the
// data first if it isn't loaded).
inline Starflight::ArtLibrary g_starflightArt;
inline bool g_starflightArtLoaded = false;
bool LoadStarflightArt(std::string& status);

// Player options, kept in options.cfg next to the Saves folder.
void LoadOptions();
void SaveOptions();

// Text in one of the original game's fonts (g_starflightArt.GetFont(1..3)).
// Each font pixel is drawn pixelW x pixelH; the original's pixels are twice
// as wide as tall.
void DrawArtText(const Starflight::Font& font, const std::string& text, Vector2 position, float pixelW,
                 float pixelH, Color color);
float ArtTextWidth(const Starflight::Font& font, const std::string& text, float pixelW);

// A decoded picture as a texture at its stored size, one texel per pixel and
// transparent where the picture is empty. Draw it twice as wide as tall for
// the original's pixel shape. The caller unloads it.
Texture2D PictureToTexture(const Starflight::Picture& picture);

void InitGameFonts();
void ShutdownGameFonts();

void DrawOutlinedText(std::shared_ptr<Font> font, const std::string& text, Vector2 position, float fontSize, int spacing, Color color);

void DrawParagraph(std::shared_ptr<Font> font, const std::string& text, Vector2 position, float maxwidth, float fontSize, int spacing, Color color, bool outlined = false);

#endif
