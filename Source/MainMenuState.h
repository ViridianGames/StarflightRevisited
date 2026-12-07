#ifndef _MAINMENUSTATE_H_
#define _MAINMENUSTATE_H_

#include "../Geist/Source/State.h"
#include "SaveGame.h"
#include "raylib.h"

#include <string>
#include <vector>

// The menu after the start-up warning: New Game, Load Game, Options, Quit.
class MainMenuState : public State
{
public:
    MainMenuState() {};
    ~MainMenuState() override {};

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    enum class Page
    {
        Main,
        Load,
        Options,
    };

    std::vector<std::string> Items() const;
    void Activate(int item);
    void OpenPage(Page page);
    Rectangle ItemRect(int item) const;

    Page m_Page = Page::Main;
    int m_Selected = 0;
    int m_Scroll = 0;
    std::vector<Starflight::SaveInfo> m_Saves;
    std::string m_Message;
    bool m_OptionsLoaded = false;
    bool m_HasSplash = false;
    Texture2D m_Splash{};
};

#endif
