#include "CrewAssignmentState.h"

#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"

#include <algorithm>

namespace
{
    const char* kOverlay = "ASSCREW-OV";

    enum TextId
    {
        kPageThroughFiles = 0xEAEC,
        kADeadCrewmember = 0xEB09,
        kFile = 0xEC2F,
        kSkills = 0xECA0,
        kScience = 0xECB6,
        kRace = 0xECD0,
        kNavigation = 0xECE4,
        kEngineering = 0xED02,
        kDurability = 0xED1C,
        kCommunications = 0xED36,
        kMedicine = 0xED52,
        kLearningRate = 0xED6C,
        kVitality = 0xED86,
        kCaptain = 0xEE14,
        kNavigator = 0xEE28,
        kScienceOfficer = 0xEE3E,
        kEngineer = 0xEE5A,
        kCommunicationsPost = 0xEE6F,
        kDoctor = 0xEE8A,
        kCrew = 0xEEA3,
        kAssignment = 0xEEB2,
        kDead = 0xF115,
        kPressToAssign = 0xF20C,
        kPressToExit = 0xF26A,
        kCantAssign = 0xF2D3,
        kFileEmpty = 0xF301,
        kReportToPersonnel = 0xF33A,
        kNoLiving = 0xF35B,
        kOnFile = 0xF37B,
    };
    constexpr int kFileSign = 0xEABE;

    // CREWMEMBER fields (as in Personnel).
    constexpr int kName = 0x0B;
    constexpr int kSkillsAt = 0x1A;
    constexpr int kVitalityAt = 0x1F;
    constexpr int kStatus = 0x20;
    constexpr int kFileNumber = 0x22;
    constexpr int kAssigned = 8;
    // ASSIGN-CREW: six 24-bit pointers, captain, science officer,
    // navigator, engineer, communications, doctor.
    constexpr int kPostsAt = 0x11;
    constexpr int kPosts = 6;
    constexpr int kLastFile = 0x18;
    constexpr double kPause = 4.5; // WEA9C

    constexpr int kBase = 9; // the file panel's base row (WEC7A)

    int Read24(const uint8_t* p)
    {
        return p[0] | (p[1] << 8) | (p[2] << 16);
    }

    void Write24(uint8_t* p, int value)
    {
        p[0] = static_cast<uint8_t>(value & 0xFF);
        p[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
        p[2] = static_cast<uint8_t>((value >> 16) & 0xFF);
    }
}

std::string CrewAssignmentState::Text(int address) const
{
    return OverlayText(kOverlay, address);
}

uint8_t* CrewAssignmentState::File()
{
    if (m_File < 0 || m_File >= static_cast<int>(m_Files.size()))
        return nullptr;
    return g_world.data.MutableInstanceBytes(m_Files[static_cast<size_t>(m_File)]);
}

uint8_t* CrewAssignmentState::Posts()
{
    const int crew = FindInstanceOfClass("ASSIGN-CREW");
    return crew ? g_world.data.MutableInstanceBytes(crew) : nullptr;
}

std::string CrewAssignmentState::HelpText() const
{
    if (m_Mode == Mode::Choosing)
        return "Up/Down: files   Space: assign";
    if (m_Mode == Mode::Done)
        return "Space: leave";
    return "";
}

void CrewAssignmentState::OnEnter()
{
    if (!g_gameInProgress)
    {
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }
    const int personnel = FindInstanceOfClass("PERSONNEL");
    m_Files = personnel ? ChildOffsets(personnel) : std::vector<int>();
    m_Ready = LoadStarflightArt(m_Status) && !Text(kCrew).empty() && !m_Files.empty() && Posts() != nullptr;
    if (!m_Ready && m_Status.empty())
        m_Status = "Crew assignment (ASSCREW-OV) is not in this STARA.COM";
    while (GetKeyPressed() != 0)
    {
    }
    ClearSteps();
    if (!m_Ready)
        return;

    DrawScreen();

    // WF3D7: the living crew members on file.
    m_Living = 0;
    for (int offset : m_Files)
    {
        const uint8_t* file = g_world.data.MutableInstanceBytes(offset);
        if (file && (file[kStatus] & 3) == 1)
            ++m_Living;
    }
    if (m_Living == 0)
    {
        // WF32E.
        const int white = Ega(Colors::kWhite);
        m_Screen.Text(Font(1), 0x29, 0x6E, Text(kReportToPersonnel), white);
        m_Screen.Text(Font(1), 0x2A, 0x64, Text(kNoLiving), white);
        m_Screen.Text(Font(1), 0x2A, 0x5A, Text(kOnFile), white);
        m_Mode = Mode::Script;
        QueueMessagePause(kPause);
        Queue([this]()
              {
                  Leave();
                  return true;
              });
        return;
    }

    // WF192: who holds each post now.
    uint8_t* posts = Posts();
    for (int post = 0; post < kPosts; ++post)
    {
        const uint8_t* crew = g_world.data.MutableInstanceBytes(Read24(posts + kPostsAt + post * 3));
        if (crew && (crew[kStatus] & kAssigned))
            ShowPostName(post);
    }

    // The green cursor on the captain's row, and the hints.
    m_CursorTop = 0xA9;
    m_CursorWidth = 0x90;
    m_Screen.XorBlock(8, m_CursorTop, m_CursorWidth, 9, Ega(Colors::kDarkGreen));
    Hints(Ega(Colors::kWhite));
    StartPost(0);
}

void CrewAssignmentState::DrawScreen()
{
    // WEDF8.
    m_Screen.Clear(Ega(Colors::kBlack));
    const int blue = Ega(Colors::kBlue);
    const int white = Ega(Colors::kWhite);
    const Starflight::Font& small = Font(1);
    SmallLogo(0x1C, 0xC3, blue, false);
    m_Screen.Text(small, 0x0A, 0xA7, Text(kCaptain), white);
    m_Screen.Text(small, 0x0A, 0x93, Text(kNavigator), white);
    m_Screen.Text(small, 0x0A, 0x9D, Text(kScienceOfficer), white);
    m_Screen.Text(small, 0x0A, 0x89, Text(kEngineer), white);
    m_Screen.Text(small, 0x0A, 0x7F, Text(kCommunicationsPost), white);
    m_Screen.Text(small, 0x0A, 0x75, Text(kDoctor), white);
    const int x = m_Screen.Text(Font(3), 0x30, 0xC2, Text(kCrew), blue) + 10;
    m_Screen.Text(Font(3), x, 0xC2, Text(kAssignment), blue);
    for (int i = 0; i < 2; ++i)
    {
        m_Screen.Line(0x9C, 0xC6 + i, 3, 0xC6 + i, blue);
        m_Screen.Line(i + 1, 0xB8, i + 1, 0xC5, blue);
        m_Screen.Line(0x9D + i, 0xB8, 0x9D + i, 0xC5, blue);
        m_Screen.Line(0x9C, 0xB6 + i, 3, 0xB6 + i, blue);
    }
    Trim(2, 0xC6, 4, blue, false);
    Trim(0x9C, 0xC6, 3, blue, false);
    Trim(2, 0xB8, 3, blue, false);
    Trim(0x9C, 0xB8, 4, blue, false);

    // WEB81: the file panel.
    const int grey = Ega(Colors::kGrey2);
    m_Screen.Fill(1, 8, 0x43, 0x49, grey);
    m_Screen.Fill(0x44, 8, 0x9D, 0x3C, grey);
    for (int i = 0; i < 2; ++i)
    {
        m_Screen.Line(i, 8, i, 0x49, blue);
        m_Screen.Line(0x9D + i, 8, 0x9D + i, 0x3C, blue);
        m_Screen.Line(2, 6 + i, 0x9C, 6 + i, blue);
        m_Screen.Line(0x44, 0x3D + i, 0x9C, 0x3D + i, blue);
        m_Screen.Line(2, 0x4A + i, 0x41, 0x4A + i, blue);
        m_Screen.Line(0x42 + i, 0x3F, 0x42 + i, 0x49, blue);
    }
    const int after = m_Screen.Text(small, 0x0A, 0x47, Text(kFile), blue) + 2;
    if (const uint8_t* sign = g_starflightData.OverlayData(kOverlay, kFileSign, 4))
        m_Screen.Bitmap(sign, 5, 5, after, 0x47, blue);
    const int trims[][3] = { { 1, 8, 3 },     { 1, 0x4A, 4 },    { 0x41, 0x4A, 3 },
                             { 0x9C, 8, 4 },  { 0x9C, 0x3D, 3 }, { 0x43, 0x3F, 3 } };
    for (const auto& trim : trims)
        Trim(trim[0], trim[1], trim[2], blue, false);

    // WEC86: the labels.
    m_Screen.Text(small, 0x0A, 0x29 + kBase, Text(kSkills), blue);
    m_Screen.Text(small, 0x0F, 0x22 + kBase, Text(kScience), blue);
    m_Screen.Text(small, 0x61, 0x22 + kBase, Text(kRace), blue);
    m_Screen.Text(small, 0x0F, 0x1B + kBase, Text(kNavigation), blue);
    m_Screen.Text(small, 0x0F, 0x14 + kBase, Text(kEngineering), blue);
    m_Screen.Text(small, 0x61, 0x14 + kBase, Text(kDurability), blue);
    m_Screen.Text(small, 0x0F, 0x0D + kBase, Text(kCommunications), blue);
    m_Screen.Text(small, 0x0F, 0x06 + kBase, Text(kMedicine), blue);
    m_Screen.Text(small, 0x61, 0x06 + kBase, Text(kLearningRate), blue);
    m_Screen.Text(small, 0x57, 0x30 + kBase, Text(kVitality), blue);
}

void CrewAssignmentState::ShowFile()
{
    // WF019 and WEF47.
    const uint8_t* file = File();
    if (!file)
        return;
    const int grey = Ega(Colors::kGrey2);
    const int white = Ega(Colors::kWhite);
    const Starflight::Font& small = Font(1);
    auto blank = [&](int characters, int y, int x) { m_Screen.Fill(x, y - 4, x + characters * 4, y, grey); };
    blank(0x0E, 0x30 + kBase, 0x0A);
    blank(3, 0x30 + kBase, 0x7A);
    for (int i = 0; i < 5; ++i)
    {
        const int y = i * 7 + 6 + kBase;
        blank(3, y, 0x4A);
        blank(2 + (i == 4 ? 5 : 0), y, 0x8D + (i == 4 ? -22 : 0));
    }
    blank(2, 0x3D + kBase, 0x28);
    m_Screen.Text(small, 0x28, 0x3D + kBase, RightAligned(file[kFileNumber] + 1, 2), white);

    if (ReadWord(file + kStatus) & 3)
    {
        const uint8_t* race = g_world.data.RecordBytes(ClassIdByName("CREWMEMBER"), file[10]);
        if (file[kName] > 0)
            m_Screen.Text(small, 0x0A, 0x30 + kBase,
                          std::string(reinterpret_cast<const char*>(file + kName + 1), std::min<int>(file[kName], 14)),
                          white);
        m_Screen.Text(small, 0x7A, 0x30 + kBase, RightAligned(file[kVitalityAt], 3), white);
        const int rows[5] = { 0x22, 0x1B, 0x14, 0x0D, 0x06 };
        for (int i = 0; i < 5; ++i)
            m_Screen.Text(small, 0x4A, rows[i] + kBase, RightAligned(file[kSkillsAt + i], 3), white);
        if (race)
        {
            m_Screen.Text(small, 0x77, 0x22 + kBase,
                          std::string(reinterpret_cast<const char*>(race + 1), std::min<int>(race[0], 7)), white);
            m_Screen.Text(small, 0x8D, 0x14 + kBase, RightAligned(race[0x13], 2), white);
            m_Screen.Text(small, 0x8D, 0x06 + kBase, RightAligned(race[0x12], 2), white);
        }
    }
    m_Screen.Text(Font(3), 0x41, kBase + 0x33, Text(kDead), (file[kStatus] & 2) ? Ega(Colors::kRed) : grey);
}

void CrewAssignmentState::PageFiles(int dy)
{
    // WEDC4: back while not at the first file; on while a later file is in
    // use and not at the last.
    uint8_t* file = File();
    if (!file || dy == 0)
        return;
    if (dy < 0 && file[kFileNumber] > 0)
    {
        --m_File;
    }
    else if (dy > 0)
    {
        bool later = false;
        for (size_t i = static_cast<size_t>(m_File) + 1; i < m_Files.size(); ++i)
        {
            const uint8_t* other = g_world.data.MutableInstanceBytes(m_Files[i]);
            later = later || (other && other[kStatus] > 0);
        }
        if (later && file[kFileNumber] < kLastFile && m_File + 1 < static_cast<int>(m_Files.size()))
            ++m_File;
    }
    ShowFile();
}

void CrewAssignmentState::Hints(int color)
{
    // WF1EC.
    if (m_Living > 1)
        m_Screen.Text(Font(1), 0x22, 0x5B, Text(kPageThroughFiles), color);
    m_Screen.Text(Font(1), 0x0A, 0x55, Text(kPressToAssign), color);
}

void CrewAssignmentState::ShowPostName(int post)
{
    // WF128.
    const uint8_t* posts = Posts();
    const uint8_t* crew = g_world.data.MutableInstanceBytes(Read24(posts + kPostsAt + post * 3));
    const int y = 0xA7 - post * 10;
    m_Screen.Fill(0x5F, y - 4, 0x5F + 14 * 4, y, Ega(Colors::kBlack));
    if (crew && crew[kName] > 0)
        m_Screen.Text(Font(1), 0x5F, y,
                      std::string(reinterpret_cast<const char*>(crew + kName + 1), std::min<int>(crew[kName], 14)),
                      Ega(Colors::kWhite));
}

void CrewAssignmentState::StartPost(int post)
{
    // The loop in (U-ASSCREW): start on the crew member at this post, or
    // else on the one chosen for the post before.
    m_Post = post;
    const uint8_t* posts = Posts();
    int offset = Read24(posts + kPostsAt + post * 3);
    const uint8_t* crew = g_world.data.MutableInstanceBytes(offset);
    if (!crew || !(crew[kStatus] & kAssigned))
        offset = post == 0 ? m_Files.front() : Read24(posts + kPostsAt + (post - 1) * 3);
    const auto found = std::find(m_Files.begin(), m_Files.end(), offset);
    m_File = found == m_Files.end() ? 0 : static_cast<int>(found - m_Files.begin());
    ShowFile();
    m_Mode = Mode::Choosing;
}

void CrewAssignmentState::Assign()
{
    uint8_t* file = File();
    if (!file)
        return;
    if ((file[kStatus] & 3) != 1)
    {
        // WF2B1.
        Hints(Ega(Colors::kBlack));
        const int white = Ega(Colors::kWhite);
        int x = 0x2C;
        int characters = 0x12;
        if (ReadWord(file + kStatus) & 2)
        {
            x = 0x0A;
            characters = 0x22;
            const int after = m_Screen.Text(Font(1), x, 0x5B, Text(kCantAssign), white);
            m_Screen.Text(Font(1), after, 0x5B, Text(kADeadCrewmember), white);
        }
        else
        {
            m_Screen.Text(Font(1), x, 0x5B, Text(kFileEmpty), white);
        }
        m_Mode = Mode::Script;
        QueueMessagePause(kPause);
        Queue([this, x, characters]()
              {
                  m_Screen.Fill(x, 0x5B - 4, x + characters * 4, 0x5B, Ega(Colors::kBlack));
                  Hints(Ega(Colors::kWhite));
                  m_Mode = Mode::Choosing;
                  return true;
              });
        return;
    }

    // WF238: the cursor moves down a row (after the doctor it goes, and
    // the hints give way to "PRESS SPACEBAR TO EXIT").
    const int green = Ega(Colors::kDarkGreen);
    m_Screen.XorBlock(8, m_CursorTop, m_CursorWidth, 9, green);
    int row = m_Post;
    int color = green;
    if (row == kPosts - 1)
    {
        ++row;
        m_CursorWidth = 0x12;
        Hints(Ega(Colors::kBlack));
        m_Screen.Text(Font(1), 0x25, 0x55, Text(kPressToExit), Ega(Colors::kWhite));
        color = Ega(Colors::kBlack);
    }
    m_CursorTop = 0xA9 - (row + 1) * 10;
    m_Screen.XorBlock(8, m_CursorTop, m_CursorWidth, 9, color);

    // WF1CE: the post takes this crew member.
    Write24(Posts() + kPostsAt + m_Post * 3, m_Files[static_cast<size_t>(m_File)]);
    ShowPostName(m_Post);

    if (m_Post + 1 < kPosts)
        StartPost(m_Post + 1);
    else
        Finish();
}

void CrewAssignmentState::Finish()
{
    // WF409: only the six at their posts carry the assigned bit.
    for (int offset : m_Files)
    {
        if (uint8_t* file = g_world.data.MutableInstanceBytes(offset))
            file[kStatus] &= static_cast<uint8_t>(~kAssigned);
    }
    const uint8_t* posts = Posts();
    for (int post = 0; post < kPosts; ++post)
    {
        if (uint8_t* crew = g_world.data.MutableInstanceBytes(Read24(posts + kPostsAt + post * 3)))
            crew[kStatus] |= kAssigned;
    }
    m_Mode = Mode::Done;
}

void CrewAssignmentState::Update()
{
    if (!m_Ready)
    {
        if (IsKeyPressed(KEY_ESCAPE))
            Leave();
        return;
    }
    if (HandleGameMenu(m_Mode != Mode::Script && !Busy()))
        return;
    ReadInput();
    if (!Busy())
    {
        if (m_Mode == Mode::Choosing)
        {
            if (m_Input.dy != 0)
                PageFiles(m_Input.dy);
            if (m_Input.trigger)
            {
                m_Input = Input{};
                Assign();
            }
        }
        else if (m_Mode == Mode::Done && m_Input.any)
        {
            Leave();
            return;
        }
    }
    RunSteps();
}
