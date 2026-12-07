#ifndef _TITLESTATE_H_
#define _TITLESTATE_H_

#include "../Geist/Source/State.h"
#include "raylib.h"

#include <vector>

class TitleState : public State
{
public:
    TitleState() {};
    ~TitleState() override {};

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    struct Star
    {
        Vector2 m_Position;
        Color m_Color;
    };

    void DrawShortcuts(float y) const;

    // The original title picture, once the art is loaded.
    bool m_HasSplash = false;
    Texture2D m_Splash{};

    // Backdrop for when the original data isn't there.
    std::vector<Star> m_Stars;
};

#endif