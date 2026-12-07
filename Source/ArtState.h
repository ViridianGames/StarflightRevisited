#ifndef _ARTSTATE_H_
#define _ARTSTATE_H_

#include "../Geist/Source/State.h"
#include "raylib.h"

#include <string>

// Browse the pictures, icons and fonts decoded from the original data, at the
// game's 2:1 pixel aspect.
class ArtState : public State
{
public:
    ArtState() {};
    ~ArtState() override {};

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    void Select(int index);
    int VisibleRows() const;
    void ReleaseTexture();

    bool m_Loaded = false;
    std::string m_Status;
    int m_Selected = 0;
    int m_Scroll = 0;
    int m_TextureIndex = -1; // item the texture holds
    Texture2D m_Texture{};
};

#endif
