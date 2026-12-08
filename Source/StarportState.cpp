#include "StarportState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"
#include "PreflightState.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace
{
    // Addresses in the PORTMENU overlay, as the original uses them.
    const char* kOverlay = "PORTMENU-OV";
    constexpr int kFramesAddress = 0xF0B5;   // walker frames, 9 x 12, 14 bytes each
    constexpr int kFrameCount = 11;
    constexpr int kFrameBytes = 14;
    constexpr int kFaceBarsAddress = 0xF0A7; // per direction: colour, width, x offset
    constexpr int kStepsAddress = 0xF151;    // walk steps: delay, dy, dx, frame (signed bytes)
    constexpr int kStepsBytes = 56;
    constexpr int kWallsAddress = 0xEEB5;    // count, then 7 bytes a wall
    constexpr int kDoorsAddress = 0xECF1;    // count, then y low, y high, x low, x high
    constexpr int kStartXAddress = 0xEA6B;
    constexpr int kStartYAddress = 0xEA6F;
    // The words that give each door's name (a counted string follows their
    // first two bytes), in door order.
    constexpr int kDoorNameWords[] = { 0xED62, 0xED72, 0xED88, 0xEDA1, 0xEDB3, 0xEDBE, 0xEDCF };

    // Door numbers, in the door table's order.
    constexpr int kPersonnelDoor = 1;
    constexpr int kCrewAssignmentDoor = 2;
    constexpr int kShipConfigurationDoor = 3;
    constexpr int kTradeDepotDoor = 4;
    constexpr int kBankDoor = 5;
    constexpr int kOperationsDoor = 6;
    constexpr int kDockingBayDoor = 7;

    constexpr int kWidth = 160;
    constexpr int kHeight = 200;
    constexpr int kWalkerWidth = 9;
    constexpr int kWalkerHeight = 12;

    // The four walks: where their steps start in the table, how many steps,
    // which way the walker then faces, and which axis the walls hold.
    struct Walk
    {
        int offset;
        int count;
        int direction;
        bool horizontal;
    };
    constexpr Walk kRight{ 0, 5, 1, true };
    constexpr Walk kLeft{ 20, 5, 2, true };
    constexpr Walk kUp{ 40, 2, 3, false };
    constexpr Walk kDown{ 48, 2, 0, false };

    // Idle: after 40 seconds standing still the walker may tap a foot, about
    // once in 1500 checks, four taps.
    constexpr double kIdleBeforeTap = 40.0;
    constexpr int kTapChance = 1500;
    constexpr int kTapToggles = 8;

    constexpr double kMessageSeconds = 3.0;

    Color Ega(int index)
    {
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
        Starflight::DataArchive::EgaIndexToRgb(index, r, g, b);
        return Color{ r, g, b, 255 };
    }

    bool Bit(const uint8_t* bitmap, int index)
    {
        const int word = bitmap[(index / 16) * 2] | (bitmap[(index / 16) * 2 + 1] << 8);
        return (word & (1 << (15 - index % 16))) != 0;
    }
}

void StarportState::Init(const std::string& /*configfile*/)
{
}

void StarportState::Shutdown()
{
    if (m_HasPicture)
        UnloadTexture(m_Picture);
    m_HasPicture = false;
}

bool StarportState::LoadTables()
{
    const Starflight::DataArchive& data = g_starflightData;

    const uint8_t* frames = data.OverlayData(kOverlay, kFramesAddress, kFrameCount * kFrameBytes);
    const uint8_t* bars = data.OverlayData(kOverlay, kFaceBarsAddress, 12);
    const uint8_t* steps = data.OverlayData(kOverlay, kStepsAddress, kStepsBytes);
    const uint8_t* wallCount = data.OverlayData(kOverlay, kWallsAddress, 1);
    const uint8_t* doorCount = data.OverlayData(kOverlay, kDoorsAddress, 1);
    const uint8_t* startX = data.OverlayData(kOverlay, kStartXAddress, 2);
    const uint8_t* startY = data.OverlayData(kOverlay, kStartYAddress, 2);
    if (!frames || !bars || !steps || !wallCount || !doorCount || !startX || !startY)
        return false;

    m_Frames.assign(frames, frames + kFrameCount * kFrameBytes);
    std::copy_n(bars, 12, m_FaceBars.begin());
    m_WalkSteps.assign(reinterpret_cast<const int8_t*>(steps), reinterpret_cast<const int8_t*>(steps) + kStepsBytes);
    m_StartX = startX[0] | (startX[1] << 8);
    m_StartY = startY[0] | (startY[1] << 8);

    const uint8_t* walls = data.OverlayData(kOverlay, kWallsAddress + 1, *wallCount * 7);
    if (!walls)
        return false;
    m_Walls.clear();
    for (int i = 0; i < *wallCount; ++i)
    {
        const uint8_t* w = walls + i * 7;
        m_Walls.push_back(Wall{ w[0], w[1], w[2], w[3], static_cast<int16_t>(w[4] | (w[5] << 8)), w[6] });
    }

    const uint8_t* doors = data.OverlayData(kOverlay, kDoorsAddress + 1, *doorCount * 4);
    if (!doors)
        return false;
    m_Doors.clear();
    for (int i = 0; i < *doorCount; ++i)
    {
        Door door{ doors[i * 4], doors[i * 4 + 1], doors[i * 4 + 2], doors[i * 4 + 3], "" };
        if (i < static_cast<int>(sizeof(kDoorNameWords) / sizeof(kDoorNameWords[0])))
        {
            const uint8_t* length = data.OverlayData(kOverlay, kDoorNameWords[i] + 2, 1);
            const uint8_t* text = length ? data.OverlayData(kOverlay, kDoorNameWords[i] + 3, *length) : nullptr;
            if (text)
                door.name.assign(reinterpret_cast<const char*>(text), *length);
        }
        m_Doors.push_back(door);
    }
    return true;
}

void StarportState::OnEnter()
{
    if (!g_gameInProgress)
    {
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }
    if (!m_Ready)
    {
        m_Ready = LoadStarflightArt(m_Status) && LoadTables();
        if (!m_Ready && m_Status.empty())
            m_Status = "The starport tables are not in this STARB.COM";
    }
    if (m_Ready && !m_HasPicture)
    {
        if (const Starflight::ArtItem* port = g_starflightArt.Find("STARPORT"))
        {
            m_Picture = PictureToTexture(port->picture);
            m_HasPicture = true;
        }
    }
    while (GetKeyPressed() != 0)
    {
    }
    ReadWorld();
}

void StarportState::OnExit()
{
    if (m_Ready)
        WriteWorld();
}

void StarportState::ReadWorld()
{
    const Starflight::Variables& vars = g_world.variables;
    m_X = static_cast<int>(vars.GetInt("port.x", m_StartX));
    m_Y = static_cast<int>(vars.GetInt("port.y", m_StartY));
    m_Frame = 0;
    m_Direction = 0;
    m_Door = 0;
    m_Queue.clear();
    m_TapCount = 0;
    m_LastWalkTime = GetTime();
    CheckDoors();
    WriteWorld();
}

void StarportState::WriteWorld()
{
    Starflight::Variables& vars = g_world.variables;
    vars.SetString("location", "starport");
    vars.SetString("save.summary", "Starport");
    vars.SetInt("port.x", m_X);
    vars.SetInt("port.y", m_Y);
}

void StarportState::QueueWalk(int offset, int count, int direction, bool horizontal)
{
    for (int i = 0; i < count; ++i)
    {
        const int at = offset + i * 4;
        if (at + 3 >= static_cast<int>(m_WalkSteps.size()))
            break;
        Step step;
        step.delay = m_WalkSteps[static_cast<size_t>(at)];
        step.dy = m_WalkSteps[static_cast<size_t>(at + 1)];
        step.dx = m_WalkSteps[static_cast<size_t>(at + 2)];
        step.frame = static_cast<uint8_t>(m_WalkSteps[static_cast<size_t>(at + 3)]);
        step.direction = direction;
        step.horizontal = horizontal;
        step.last = i == count - 1;
        m_Queue.push_back(step);
    }
}

void StarportState::KeepInside(bool horizontal)
{
    // As the original: each wall whose span the walker is in pushes it back
    // to the wall's side. Walls are checked on the axis being walked.
    for (const Wall& wall : m_Walls)
    {
        const bool inY = m_Y >= std::min(wall.y1, wall.y2) && m_Y <= std::max(wall.y1, wall.y2);
        const bool inX = m_X >= std::min(wall.x1, wall.x2) && m_X <= std::max(wall.x1, wall.x2);
        const int dy = wall.y1 - wall.y2;
        const int dx = wall.x1 - wall.x2;
        if (horizontal && inY)
        {
            const int edge = dx == 0 ? wall.x1 : (dy == 0 ? 0 : (m_Y - wall.offset) * dx / dy);
            m_X = (wall.flags & 1) ? std::min(m_X, edge) : std::max(m_X, edge);
        }
        if (!horizontal && inX)
        {
            const int edge = dy == 0 ? wall.y1 : (dx == 0 ? 0 : m_X * dy / dx) + wall.offset;
            m_Y = (wall.flags & 2) ? std::min(m_Y, edge) : std::max(m_Y, edge);
        }
    }
}

void StarportState::CheckDoors()
{
    auto inside = [&](const Door& door)
    {
        return m_Y >= door.yLow && m_Y < door.yHigh && m_X >= door.xLow && m_X < door.xHigh;
    };
    if (m_Door == 0)
    {
        for (size_t i = 0; i < m_Doors.size(); ++i)
        {
            if (inside(m_Doors[i]))
            {
                m_Door = static_cast<int>(i) + 1;
                break;
            }
        }
    }
    else if (!inside(m_Doors[static_cast<size_t>(m_Door - 1)]))
    {
        m_Door = 0;
    }
}

void StarportState::ApplyStep(const Step& step)
{
    m_Frame = step.frame;
    m_Direction = step.direction;
    m_X += step.dx;
    m_Y += step.dy;
    KeepInside(step.horizontal);
    // A negative delay is also a footstep sound in the original (not played yet).
    m_NextStepTime = GetTime() + std::abs(step.delay) * 0.75 / 1000.0;
    if (step.last)
        CheckDoors();
    WriteWorld();
}

void StarportState::EnterDoor()
{
    // DO-ROOM: the door's number picks the room. While evaluations wait
    // at Operations (?>OP) the other rooms refuse with a beep (WEA7F).
    int state = -1;
    switch (m_Door)
    {
    case kPersonnelDoor:
        state = STATE_PERSONNELSTATE;
        break;
    case kCrewAssignmentDoor:
        state = STATE_CREWASSIGNMENTSTATE;
        break;
    case kTradeDepotDoor:
        state = STATE_TRADEDEPOTSTATE;
        break;
    case kShipConfigurationDoor:
        state = STATE_SHIPCONFIGSTATE;
        break;
    case kBankDoor:
        state = STATE_BANKSTATE;
        break;
    case kOperationsDoor:
        state = STATE_OPERATIONSSTATE;
        break;
    default:
        break;
    }
    if (state >= 0 && m_Door != kOperationsDoor && GameVariable("?>OP") != 0)
        return;
    if (state >= 0)
    {
        WriteWorld();
        g_StateMachine->MakeStateTransition(state);
        return;
    }
    if (m_Door != kDockingBayDoor)
        return;

    // WEBA2: the pre-flight check; if the ship may go, the takeoff and
    // its autosave. Space flight itself is not built yet.
    WriteWorld();
    Launch::g_problems = Launch::PreflightProblems();
    if (Launch::g_problems != 0)
    {
        g_StateMachine->MakeStateTransition(STATE_PREFLIGHTSTATE);
        return;
    }
    Launch::Takeoff();
    std::string status;
    AutoSave("Takeoff", status);
    m_Message = "CLEARED FOR LAUNCH. SPACE FLIGHT IS NOT BUILT YET";
    m_MessageTime = GetTime();
}

void StarportState::Update()
{
    if (!m_Ready)
    {
        if (IsKeyPressed(KEY_ESCAPE))
            g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }

    if (m_Menu.IsOpen())
    {
        switch (m_Menu.Update())
        {
        case GameMenu::Result::Loaded:
            ReadWorld();
            m_Message = "GAME LOADED";
            m_MessageTime = GetTime();
            break;
        case GameMenu::Result::QuitToMenu:
            g_gameInProgress = false;
            g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
            break;
        default:
            break;
        }
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE))
    {
        m_Queue.clear();
        m_Menu.Open();
        return;
    }
    if (HandleQuickKeys(m_Message))
        ReadWorld();
    if (IsKeyPressed(KEY_F5) || IsKeyPressed(KEY_F9))
        m_MessageTime = GetTime();

    const double now = GetTime();

    // Finish the walk in progress, one step at a time.
    if (!m_Queue.empty())
    {
        if (now >= m_NextStepTime)
        {
            const Step step = m_Queue.front();
            m_Queue.erase(m_Queue.begin());
            ApplyStep(step);
        }
        return;
    }

    // A new walk: across first, then up or down, as the original does.
    const int dx = (IsKeyDown(KEY_RIGHT) ? 1 : 0) - (IsKeyDown(KEY_LEFT) ? 1 : 0);
    const int dy = (IsKeyDown(KEY_UP) ? 1 : 0) - (IsKeyDown(KEY_DOWN) ? 1 : 0);
    if (dx != 0 || dy != 0)
    {
        if (dx > 0)
            QueueWalk(kRight.offset, kRight.count, kRight.direction, kRight.horizontal);
        else if (dx < 0)
            QueueWalk(kLeft.offset, kLeft.count, kLeft.direction, kLeft.horizontal);
        if (dy > 0)
            QueueWalk(kUp.offset, kUp.count, kUp.direction, kUp.horizontal);
        else if (dy < 0)
            QueueWalk(kDown.offset, kDown.count, kDown.direction, kDown.horizontal);
        m_LastWalkTime = now;
        m_TapCount = 0;
        m_NextStepTime = now;
        return;
    }

    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))
    {
        if (m_Door != 0)
            EnterDoor();
        return;
    }

    // Standing still: face front, and now and then tap a foot.
    if (m_Frame != 0)
    {
        m_Frame = 0;
        m_Direction = 0;
    }
    if (m_TapCount > 0)
    {
        if (now >= m_NextTapTime)
        {
            --m_TapCount;
            m_NextTapTime = now + ((m_TapCount % 2) ? 0.05 : 0.15);
        }
    }
    else if (now - m_LastWalkTime >= kIdleBeforeTap && std::rand() % kTapChance == 0)
    {
        m_TapCount = kTapToggles;
        m_NextTapTime = now;
    }
}

void StarportState::DrawScene(Vector2 origin)
{
    // The original's 160 x 200 screen, each pixel drawn 2 x 1.
    if (m_HasPicture)
        DrawTexturePro(m_Picture, Rectangle{ 0, 0, static_cast<float>(m_Picture.width), static_cast<float>(m_Picture.height) },
                       Rectangle{ origin.x, origin.y, m_Picture.width * 2.0f, static_cast<float>(m_Picture.height) },
                       Vector2{ 0, 0 }, 0.0f, WHITE);
    auto plot = [&](int x, int y, int w, int h, Color color)
    {
        DrawRectangle(static_cast<int>(origin.x) + x * 2, static_cast<int>(origin.y) + y, w * 2, h, color);
    };

    // The walker. Frame 0 is the standing frame; a foot tap flips two of its
    // pixels (the original XORs 0x8040 into its seventh word).
    std::array<uint8_t, kFrameBytes> frame{};
    std::copy_n(m_Frames.begin() + m_Frame * kFrameBytes, kFrameBytes, frame.begin());
    if (m_Frame == 0 && (m_TapCount % 2) == 1)
    {
        frame[12] ^= 0x40;
        frame[13] ^= 0x80;
    }
    const int top = kHeight - 1 - m_Y;
    const Color white = Ega(15);
    for (int i = 0; i < kWalkerWidth * kWalkerHeight; ++i)
    {
        if (Bit(frame.data(), i))
            plot(m_X + i % kWalkerWidth, top + i / kWalkerWidth, 1, 1, white);
    }

    // The face: a two-row bar near the top whose colour, width and place
    // depend on which way the walker faces.
    const uint8_t* bar = &m_FaceBars[static_cast<size_t>(m_Direction * 3)];
    plot(m_X + bar[2], top + 2, bar[1], 2, Ega(bar[0] & 0x0F));

    // In a doorway, its name across the top of the screen in the small font.
    if (m_Door != 0)
    {
        const std::string& name = m_Doors[static_cast<size_t>(m_Door - 1)].name;
        const float x = static_cast<float>(0x50 - static_cast<int>(name.size()) * 2) * 2.0f;
        DrawArtText(g_starflightArt.GetFont(1), name, Vector2{ origin.x + x, origin.y }, 2.0f, 1.0f, white);
    }
}

void StarportState::Draw()
{
    ClearBackground(BLACK);
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);

    if (!m_Ready)
    {
        DrawOutlinedText(g_font, m_Status, Vector2{ 8.0f, 40.0f }, g_fontDrawSize, 1, RED);
        DrawOutlinedText(g_smallFont, "ESC: main menu", Vector2{ 8.0f, screenH - 16.0f }, g_smallFontDrawSize, 1, LIGHTGRAY);
        return;
    }

    // The scene at 320 x 200, placed as the title picture is.
    const float top = std::floor((screenH - 200.0f) * 0.5f) - 10.0f;
    DrawScene(Vector2{ std::floor((screenW - 320.0f) * 0.5f), top });

    const std::string help = "Arrows: walk   Enter: go in   Esc: game menu   F5: quick save   F9: quick load";
    const float helpWidth = MeasureTextEx(*g_smallFont, help.c_str(), g_smallFontDrawSize, 1).x;
    DrawOutlinedText(g_smallFont, help, Vector2{ std::floor((screenW - helpWidth) * 0.5f), screenH - 12.0f },
                     g_smallFontDrawSize, 1, DARKGRAY);

    if (!m_Message.empty() && GetTime() - m_MessageTime < kMessageSeconds)
    {
        const float width = MeasureTextEx(*g_font, m_Message.c_str(), g_fontDrawSize, 1).x;
        DrawOutlinedText(g_font, m_Message, Vector2{ std::floor((screenW - width) * 0.5f), top + 200.0f + 8.0f },
                         g_fontDrawSize, 1, Color{ 85, 255, 255, 255 });
    }

    m_Menu.Draw();
}
