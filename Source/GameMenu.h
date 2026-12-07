#ifndef _GAMEMENU_H_
#define _GAMEMENU_H_

#include "SaveGame.h"
#include "raylib.h"

#include <string>
#include <vector>

// The in-game menu ESC opens on any playable screen, as in the original:
// Resume, Save Game, Load Game, Options and Quit to Main Menu. Saving lets
// play go on. The screen that owns it calls Update() and Draw() while it is
// open and acts on what Update() returns.
class GameMenu
{
public:
    enum class Result
    {
        None,         // still open, or nothing happened
        Resumed,      // closed; carry on
        Loaded,       // a save was loaded into g_world; the screen must re-read it
        QuitToMenu,   // leave the game for the main menu
    };

    void Open();
    bool IsOpen() const { return m_Open; }
    Result Update();
    void Draw() const;

private:
    enum class Page
    {
        Main,
        Save,
        Load,
        Options,
    };

    std::vector<std::string> Items() const;
    Result Activate(int item);
    void OpenPage(Page page);
    Rectangle ItemRect(int item) const;
    int VisibleItems() const;

    bool m_Open = false;
    Page m_Page = Page::Main;
    int m_Selected = 0;
    int m_Scroll = 0;
    std::vector<Starflight::SaveInfo> m_Saves;
    std::string m_Message;
};

// Quick save (F5) and quick load (F9) for playable screens. Returns true if
// a save was loaded, so the screen re-reads the world. 'message' gets a line
// to show the player.
bool HandleQuickKeys(std::string& message);

#endif
