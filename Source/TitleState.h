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

    // Placeholder backdrop until there is real title art.
    std::vector<Star> m_Stars;
};

#endif