#ifndef _STARPORTSTATE_H_
#define _STARPORTSTATE_H_

#include "../Geist/Source/State.h"
#include "GameMenu.h"
#include "raylib.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// The starport concourse: the player's crew member walks around the ring and
// goes through its doors. A port of the original's PORTMENU overlay; the
// walker's frames and its walking, wall and door tables are read from that
// overlay in the player's data.
class StarportState : public State
{
public:
    StarportState() {};
    ~StarportState() override {};

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    // One step of a walk: wait, move, show a frame. A negative delay also
    // means a footstep sound.
    struct Step
    {
        int delay = 0;
        int dy = 0;
        int dx = 0;
        int frame = 0;
        int direction = 0;       // which way the walker faces (0 down, 1 right, 2 left, 3 up)
        bool horizontal = false; // which axis the walls are checked on
        bool last = false;       // end of a walk: check the doors
    };

    // A wall edge of the concourse floor (the original's 7-byte entries).
    struct Wall
    {
        int y1, y2, x1, x2;
        int offset;
        int flags;
    };

    struct Door
    {
        int yLow, yHigh, xLow, xHigh;
        std::string name;
    };

    bool LoadTables();
    void ReadWorld();
    void WriteWorld();
    void QueueWalk(int offset, int count, int direction, bool horizontal);
    void ApplyStep(const Step& step);
    void KeepInside(bool horizontal);
    void CheckDoors();
    void EnterDoor();
    void DrawScene(Vector2 origin);

    bool m_Ready = false;
    std::string m_Status;

    // From the overlay.
    std::vector<uint8_t> m_Frames;      // 9 x 12 bitmaps, 14 bytes each
    std::array<uint8_t, 12> m_FaceBars{}; // per direction: colour, width, x offset
    std::vector<int8_t> m_WalkSteps;    // 4 bytes a step
    std::vector<Wall> m_Walls;
    std::vector<Door> m_Doors;
    int m_StartX = 0;
    int m_StartY = 0;

    // The walker, in the original's 160 x 200 space (y counts up from the bottom).
    int m_X = 0;
    int m_Y = 0;
    int m_Frame = 0;
    int m_Direction = 0;
    int m_Door = 0;                   // 1-7 while standing in a doorway
    std::vector<Step> m_Queue;
    double m_NextStepTime = 0.0;
    double m_LastWalkTime = 0.0;
    int m_TapCount = 0;               // foot taps left in an idle tap
    double m_NextTapTime = 0.0;

    GameMenu m_Menu;
    std::string m_Message;
    double m_MessageTime = 0.0;

    bool m_HasPicture = false;
    Texture2D m_Picture{};
};

#endif
