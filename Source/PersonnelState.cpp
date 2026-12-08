#include "PersonnelState.h"

#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "Bank.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cstring>

namespace
{
    const char* kOverlay = "PERSONNEL-OV";

    // The overlay's strings, by address.
    enum TextId
    {
        kAndPressSpacebar = 0xE5E2,
        kPageThroughFiles = 0xE5FB,
        kSelectOptions = 0xE621,
        kADeadCrewmember = 0xE63E,
        kPersonnelTitle = 0xE78B,
        kFile = 0xE7AD,
        kCreate = 0xE8E1,
        kTrain = 0xE8F2,
        kDelete = 0xE902,
        kExit = 0xE913,
        kSkills = 0xE94A,
        kScience = 0xE960,
        kRace = 0xE97A,
        kNavigation = 0xE98E,
        kEngineering = 0xE9AC,
        kDurability = 0xE9C6,
        kCommunications = 0xE9E0,
        kMedicine = 0xE9FC,
        kLearningRate = 0xEA16,
        kVitality = 0xEA30,
        kDead = 0xEA70,
        kType = 0xEBF1,
        kHeight = 0xEC0E,
        kPoint = 0xEC29,
        kMeters = 0xEC2F,
        kWeight = 0xEC3D,
        kKilograms = 0xEC50,
        kTypeName = 0xEE1D,
        kBalance = 0xEEAB,
        kCost = 0xEEBC,
        kHowMany = 0xEEDE,
        kQuestion = 0xEF07,
        kNameOnFile = 0xEF5F,
        kChooseAnother = 0xEF88,
        kRe = 0xEFD3,
        kSelectRace = 0xF0F5,
        kNotEmpty = 0xF12D,
        kSelectSkill = 0xF16E,
        kCantTrain = 0xF1AA,
        kNoOneToTrain = 0xF1CB,
        kInsufficientFunds = 0xF20F,
        kMaximumTraining = 0xF256,
        kMaximumAttained = 0xF285,
        kAndroids = 0xF37F,
        kAlreadyEmpty = 0xF40D,
        kDeleteThis = 0xF43E,
        kNoYes = 0xF460,
    };

    // Tables in the overlay.
    constexpr int kFileSign = 0xE5B0;     // the 5 x 5 '#' after "FILE"
    constexpr int kMenuCursors = 0xE864;  // CREATE TRAIN DELETE EXIT
    constexpr int kSkillCursors = 0xF2B6; // the five skills

    // CREWMEMBER instance fields.
    constexpr int kName = 0x0B;      // counted string, 15 bytes
    constexpr int kSkillsAt = 0x1A;  // science, navigation, engineering, communications, medicine
    constexpr int kVitalityAt = 0x1F;
    constexpr int kStatus = 0x20;    // bit 0 on file, bit 1 dead
    constexpr int kFileNumber = 0x22;
    // CREWMEMBER record (the race) fields.
    constexpr int kRaceName = 0x00;   // counted string, 8 bytes
    constexpr int kStartSkills = 0x08;
    constexpr int kMaxSkills = 0x0D;
    constexpr int kLearning = 0x12;
    constexpr int kDurabilityAt = 0x13;
    // PSTATS record fields.
    constexpr int kTypeAt = 0x00;
    constexpr int kHeightAt = 0x09;
    constexpr int kWeightAt = 0x0A;

    constexpr int kRaces = 5;
    constexpr int kAndroid = 4;
    constexpr int kFiles = 0x19;
    constexpr int kLastFile = 0x18;
    constexpr int kSessionCost = 300;
    constexpr double kPause = 3.5; // WEE3F

    const char* kRacePictures[kRaces] = { "HUM-PIC", "VEL-PIC", "THR-PIC", "ELO-PIC", "AND-PIC" };

    // The labels' base row (WE91E).
    constexpr int kBase = 0x81;

    // Menu items.
    constexpr int kCreateItem = 0;
    constexpr int kTrainItem = 1;
    constexpr int kDeleteItem = 2;
}

std::string PersonnelState::Text(int address) const
{
    return OverlayText(kOverlay, address);
}

uint8_t* PersonnelState::File()
{
    if (m_File < 0 || m_File >= static_cast<int>(m_Files.size()))
        return nullptr;
    return g_world.data.MutableInstanceBytes(m_Files[static_cast<size_t>(m_File)]);
}

void PersonnelState::OnEnter()
{
    if (!g_gameInProgress)
    {
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }
    const int personnel = FindInstanceOfClass("PERSONNEL");
    m_Files = personnel ? ChildOffsets(personnel) : std::vector<int>();
    m_Ready = LoadStarflightArt(m_Status) && !Text(kPersonnelTitle).empty() && !m_Files.empty() &&
              ClassIdByName("CREWMEMBER") >= 0 && ClassIdByName("PSTATS") >= 0;
    if (!m_Ready && m_Status.empty())
        m_Status = "Personnel (PERSONNEL-OV) is not in this STARA.COM";
    while (GetKeyPressed() != 0)
    {
    }
    ClearSteps();
    if (!m_Ready)
        return;

    // (U-PFILE): start a purchase, open the first file.
    Bank::InitBalance();
    m_File = 0;
    m_Cursor = 0;
    m_Mode = Mode::Menu;
    DrawScreen();
    ShowFile();
    BackToMenu();
}

std::string PersonnelState::HelpText() const
{
    switch (m_Mode)
    {
    case Mode::Menu:
        return "Left/Right: choose   Up/Down: files   Space: select   Esc: game menu";
    case Mode::Race:
        return "Up/Down: race   Space: choose";
    case Mode::Skill:
        return "Up/Down: skill   Space: choose";
    case Mode::YesNo:
        return "Left: no   Right: yes";
    default:
        return "";
    }
}

void PersonnelState::DrawScreen()
{
    // WF497: DARK, the frame (WE6C5), the bar (WE877), the cursor and the labels (WE92A).
    m_Screen.Clear(Ega(Colors::kBlack));
    const int grey = Ega(Colors::kGrey2);
    m_Screen.Fill(1, 0x1C, 0x43, 0xC3, grey);
    m_Screen.Fill(0x44, 0x1C, 0x9D, 0xB6, grey);
    const int blue = Ega(Colors::kDarkBlue);
    for (int i = 0; i < 2; ++i)
    {
        m_Screen.Line(i + 1, 0x1C, i + 1, 0xC3, blue);
        m_Screen.Line(0x9D + i, 0x1C, 0x9D + i, 0xB6, blue);
        m_Screen.Line(3, 0x1A + i, 0x9C, 0x1A + i, blue);
        m_Screen.Line(0x44, 0xB7 + i, 0x9C, 0xB7 + i, blue);
        m_Screen.Line(3, 0xC4 + i, 0x41, 0xC4 + i, blue);
        m_Screen.Line(0x42 + i, 0xB9, 0x42 + i, 0xC3, blue);
    }
    SmallLogo(0x4E, 0xC5, blue, false);
    m_Screen.Text(Font(3), 0x5F, 0xC4, Text(kPersonnelTitle), blue);
    int x = m_Screen.Text(Font(1), 0x0A, 0xBD, Text(kFile), blue) + 2;
    if (const uint8_t* sign = g_starflightData.OverlayData(kOverlay, kFileSign, 4))
        m_Screen.Bitmap(sign, 5, 5, x, 0xBD, blue);
    const int trims[][3] = { { 2, 0x1C, 3 },    { 2, 0xC4, 4 },    { 0x41, 0xC4, 3 },
                             { 0x9C, 0x1C, 4 }, { 0x9C, 0xB7, 3 }, { 0x43, 0xB9, 3 } };
    for (const auto& trim : trims)
        Trim(trim[0], trim[1], trim[2], blue, false);

    const int white = Ega(Colors::kWhite);
    m_Screen.Line(0x9F, 1, 1, 1, white);
    m_Screen.Line(0x9F, 0x0B, 1, 0x0B, white);
    m_Screen.Line(1, 1, 1, 0x0B, white);
    m_Screen.Line(0x2B, 1, 0x2B, 0x0B, white);
    m_Screen.Line(0x51, 1, 0x51, 0x0B, white);
    m_Screen.Line(0x7B, 1, 0x7B, 0x0B, white);
    m_Screen.Line(0x9F, 1, 0x9F, 0x0B, white);
    m_Screen.Text(Font(1), 0x0B, 8, Text(kCreate), white);
    m_Screen.Text(Font(1), 0x35, 8, Text(kTrain), white);
    m_Screen.Text(Font(1), 0x5B, 8, Text(kDelete), white);
    m_Screen.Text(Font(1), 0x85, 8, Text(kExit), white);
    DrawCursorBox(g_starflightData.OverlayData(kOverlay, kMenuCursors, 17), m_Cursor, Ega(Colors::kRed));

    const Starflight::Font& small = Font(1);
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

void PersonnelState::ShowFile()
{
    // WEC5D: blank the file's values and picture, then fill them in.
    const uint8_t* file = File();
    if (!file)
        return;
    const int grey = Ega(Colors::kGrey2);
    const int white = Ega(Colors::kWhite);
    const int blue = Ega(Colors::kDarkBlue);
    const Starflight::Font& small = Font(1);
    auto blank = [&](int characters, int y, int x) { m_Screen.Fill(x, y - 4, x + characters * 4, y, grey); };

    m_Screen.Fill(5, 0x1E, 0x99, 0x80, grey);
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

    const int crewClass = ClassIdByName("CREWMEMBER");
    if (file[kStatus] & 1)
    {
        const int species = file[10];
        m_Screen.Fill(0x64, 0x1E, 0x99, 0x80, Ega(Colors::kBlack));
        if (species < kRaces)
        {
            // WEB45: the race's picture, crossed out in red if dead.
            if (const Starflight::ArtItem* picture = g_starflightArt.Find(kRacePictures[species]))
                m_Screen.Picture(picture->picture, 0x64, 0x80);
        }
        if (file[kStatus] & 2)
        {
            m_Screen.Line(0x64, 0x80, 0x99, 0x1E, Ega(Colors::kRed));
            m_Screen.Line(0x64, 0x1E, 0x99, 0x80, Ega(Colors::kRed));
        }

        // WEBCD: what the race is like.
        if (const uint8_t* stats = g_world.data.RecordBytes(ClassIdByName("PSTATS"), species))
        {
            int x = m_Screen.Text(small, 0x0A, 0x5C, Text(kType), blue);
            m_Screen.Text(small, x, 0x5C, std::string(reinterpret_cast<const char*>(stats + kTypeAt), 9), blue);
            x = m_Screen.Text(small, 0x0A, 0x50, Text(kHeight), blue);
            x = m_Screen.Text(small, x, 0x50, std::to_string(stats[kHeightAt] / 10), blue);
            x = m_Screen.Text(small, x, 0x50, Text(kPoint), blue);
            x = m_Screen.Text(small, x, 0x50, std::to_string(stats[kHeightAt] % 10) + " ", blue);
            m_Screen.Text(small, x, 0x50, Text(kMeters), blue);
            x = m_Screen.Text(small, 0x0A, 0x44, Text(kWeight), blue);
            x = m_Screen.Text(small, x, 0x44, std::to_string(stats[kWeightAt]) + " ", blue);
            m_Screen.Text(small, x, 0x44, Text(kKilograms), blue);
        }

        // WEA7D: the crew member's own values.
        const uint8_t* race = g_world.data.RecordBytes(crewClass, species);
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
                          std::string(reinterpret_cast<const char*>(race + kRaceName + 1), std::min<int>(race[kRaceName], 7)),
                          white);
            m_Screen.Text(small, 0x8D, 0x14 + kBase, RightAligned(race[kDurabilityAt], 2), white);
            m_Screen.Text(small, 0x8D, 0x06 + kBase, RightAligned(race[kLearning], 2), white);
        }
    }

    // WEA44: "DEAD" in red, or in the panel's grey.
    m_Screen.Text(Font(3), 0x41, 0x33 + kBase, Text(kDead),
                  (file[kStatus] & 2) ? Ega(Colors::kRed) : grey);
}

void PersonnelState::PageFiles(int dy)
{
    // WE82A: back while not at the first file; on while this file or a
    // later one is in use and not at the last.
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
        if ((file[kStatus] != 0 || later) && file[kFileNumber] < kLastFile &&
            m_File + 1 < static_cast<int>(m_Files.size()))
            ++m_File;
    }
    ShowFile();
}

void PersonnelState::BackToMenu()
{
    // "PAGE THROUGH FILES" and WE617.
    const int white = Ega(Colors::kWhite);
    const int black = Ega(Colors::kBlack);
    ClearMessageLine(0, black);
    MessageLine(0, 0x15, Text(kPageThroughFiles), white);
    ClearMessageLine(1, black);
    const int x = 0x50 - 0x25 * 2;
    const int after = m_Screen.Text(Font(1), x, 0x17 - 6, Text(kSelectOptions), white);
    m_Screen.Text(Font(1), after, 0x17 - 6, Text(kAndPressSpacebar), white);
    m_Mode = Mode::Menu;
}

void PersonnelState::Choose(int item)
{
    if (item == kCreateItem)
        Create();
    else if (item == kTrainItem)
        Train();
    else if (item == kDeleteItem)
        Delete();
    else
    {
        // Leaving books the training as one PERSONNEL transaction.
        Bank::Transact(Bank::kPersonnel);
        Leave();
    }
}

// ---------------------------------------------------------------------------
// Create (WF09D)

void PersonnelState::Create()
{
    const int black = Ega(Colors::kBlack);
    ClearMessageLine(0, black);
    ClearMessageLine(1, black);
    uint8_t* file = File();
    if (!file)
        return;
    if (file[kStatus] != 0)
    {
        MessageLine(0, 0x16, Text(kNotEmpty), Ega(Colors::kWhite));
        m_Mode = Mode::Script;
        QueueMessagePause(kPause);
        Queue([this]()
              {
                  BackToMenu();
                  return true;
              });
        return;
    }
    file[kName] = 0;
    std::fill(file + kSkillsAt, file + kSkillsAt + 5, 0);
    const int x = 0x50 - 0x20 * 2;
    const int after = m_Screen.Text(Font(1), x, 0x17, Text(kSelectRace), Ega(Colors::kWhite));
    m_Screen.Text(Font(1), after, 0x17, Text(kAndPressSpacebar), Ega(Colors::kWhite));
    m_Race = -1;
    ShowRace(0);
    m_Mode = Mode::Race;
}

void PersonnelState::ShowRace(int race)
{
    // WED67: the race's starting skills, the file redrawn, and the red box
    // over the race's name.
    uint8_t* file = File();
    const uint8_t* record = g_world.data.RecordBytes(ClassIdByName("CREWMEMBER"), race);
    if (!file || !record)
        return;
    const int red = Ega(Colors::kRed);
    if (m_Race >= 0)
    {
        const uint8_t* old = g_world.data.RecordBytes(ClassIdByName("CREWMEMBER"), m_Race);
        m_Screen.XorBlock(0x75, 0x24 + kBase, old[kRaceName] * 4 + 4, 9, red);
    }
    m_Race = race;
    file[10] = static_cast<uint8_t>(race);
    std::memcpy(file + kSkillsAt, record + kStartSkills, 5);
    WriteWord(file + kStatus, 1);
    file[kVitalityAt] = 100;
    ShowFile();
    m_Screen.XorBlock(0x75, 0x24 + kBase, record[kRaceName] * 4 + 4, 9, red);
}

void PersonnelState::TypeName(bool again)
{
    // WF053's loop: type a name; a name already on file can be typed again
    // or the creation given up.
    const int white = Ega(Colors::kWhite);
    if (!again)
    {
        MessageLine(0, 0x1B, Text(kTypeName), white);
        m_Screen.XorBlock(8, 0x32 + kBase, 0x3C, 9, Ega(Colors::kRed));
    }
    m_Mode = Mode::Script;
    QueueTextEntry(0x0A, 0x30 + kBase, 14, false, Ega(Colors::kGrey1),
                   [this, white](const std::string& typed)
                   {
                       std::string name = typed;
                       while (!name.empty() && name.back() == ' ')
                           name.pop_back();
                       bool taken = false;
                       for (int offset : m_Files)
                       {
                           const uint8_t* other = g_world.data.MutableInstanceBytes(offset);
                           if (other && other[kName] == name.size() &&
                               std::memcmp(other + kName + 1, name.data(), name.size()) == 0)
                               taken = true;
                       }
                       const int red = Ega(Colors::kRed);
                       if (!taken)
                       {
                           uint8_t* file = File();
                           file[kName] = static_cast<uint8_t>(name.size());
                           std::memcpy(file + kName + 1, name.data(), name.size());
                           m_Screen.XorBlock(8, 0x32 + kBase, 0x3C, 9, red);
                           ClearMessageLine(0, Ega(Colors::kBlack));
                           BackToMenu();
                           return;
                       }
                       // WEF53.
                       const int black = Ega(Colors::kBlack);
                       ClearMessageLine(0, black);
                       MessageLine(0, 0x1C, Text(kNameOnFile), white);
                       MessageLine(1, 0x24, Text(kChooseAnother), white);
                       m_Mode = Mode::YesNo;
                       Queue([this, black, white, red]()
                             {
                                 if (m_Input.dx == 0)
                                     return false;
                                 const bool retype = m_Input.dx < 0;
                                 m_Input = Input{};
                                 ClearMessageLine(0, black);
                                 ClearMessageLine(1, black);
                                 if (retype)
                                 {
                                     const int x = 0x50 - 0x1C * 2;
                                     const int after = m_Screen.Text(Font(1), x, 0x17, Text(kRe), white);
                                     m_Screen.Text(Font(1), after, 0x17, Text(kTypeName), white);
                                 }
                                 else
                                 {
                                     WriteWord(File() + kStatus, 0);
                                     ShowFile();
                                 }
                                 // The name box blanked and boxed again.
                                 m_Screen.Fill(8, 0x32 + kBase - 8, 8 + 0x3C - 1, 0x32 + kBase, Ega(Colors::kGrey2));
                                 m_Screen.XorBlock(8, 0x32 + kBase, 0x3C, 9, red);
                                 if (retype)
                                 {
                                     TypeName(true);
                                 }
                                 else
                                 {
                                     m_Screen.XorBlock(8, 0x32 + kBase, 0x3C, 9, red);
                                     ClearMessageLine(0, black);
                                     BackToMenu();
                                 }
                                 return true;
                             });
                   });
}

// ---------------------------------------------------------------------------
// Train (WF3A3)

void PersonnelState::Train()
{
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    ClearMessageLine(0, black);
    ClearMessageLine(1, black);
    uint8_t* file = File();
    if (!file)
        return;
    m_Mode = Mode::Script;
    auto pauseThenMenu = [this, black]()
    {
        QueueMessagePause(kPause);
        Queue([this, black]()
              {
                  ClearMessageLine(0, black);
                  BackToMenu();
                  return true;
              });
    };
    if (((ReadWord(file + kStatus) ^ 1) & 3) != 0)
    {
        // WF192.
        if (ReadWord(file + kStatus) & 2)
        {
            const int x = 0x50 - 0x21 * 2;
            const int after = m_Screen.Text(Font(1), x, 0x17, Text(kCantTrain), white);
            m_Screen.Text(Font(1), after, 0x17, Text(kADeadCrewmember), white);
        }
        else
        {
            MessageLine(0, 0x1D, Text(kNoOneToTrain), white);
        }
        pauseThenMenu();
        return;
    }
    if (file[10] == kAndroid)
    {
        MessageLine(0, 0x19, Text(kAndroids), white);
        pauseThenMenu();
        return;
    }
    if (!Bank::CanAfford(kSessionCost))
    {
        MessageLine(0, 0x12, Text(kInsufficientFunds), white);
        pauseThenMenu();
        return;
    }

    // WF2CD: choose the skill with the grey cursor.
    MessageLine(0, 0x10, Text(kSelectSkill), white);
    MessageLine(1, 0x12, Text(kAndPressSpacebar), white);
    m_Skill = 0;
    DrawCursorBox(g_starflightData.OverlayData(kOverlay, kSkillCursors, 21), m_Skill, Ega(Colors::kGrey1));
    m_Mode = Mode::Skill;
}

void PersonnelState::Sessions()
{
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    uint8_t* file = File();
    const uint8_t* race = g_world.data.RecordBytes(ClassIdByName("CREWMEMBER"), file[10]);
    const uint8_t* cursors = g_starflightData.OverlayData(kOverlay, kSkillCursors, 21);
    const int grey = Ega(Colors::kGrey1);
    auto finish = [this, cursors, grey, black]()
    {
        DrawCursorBox(cursors, m_Skill, grey);
        ClearMessageLine(0, black);
        ClearMessageLine(0, black);
        BackToMenu();
    };
    m_Mode = Mode::Script;

    // WF232: nothing left to learn.
    const int current = file[kSkillsAt + m_Skill];
    const int maximum = race[kMaxSkills + m_Skill];
    if (current == maximum)
    {
        ClearMessageLine(0, black);
        ClearMessageLine(1, black);
        MessageLine(0, 0x22, Text(kMaximumTraining), white);
        MessageLine(1, 0x1C, Text(kMaximumAttained), white);
        QueueMessagePause(kPause);
        Queue([this, black, finish]()
              {
                  ClearMessageLine(0, black);
                  ClearMessageLine(1, black);
                  finish();
                  return true;
              });
        return;
    }

    // WEE65: as many sessions as it takes to reach the maximum, or as the
    // balance (counted up to 100,000) pays for, whichever is fewer.
    const int learning = std::max<int>(race[kLearning], 1);
    const int needed = (maximum - current) / learning + ((maximum - current) % learning > 0 ? 1 : 0);
    const int64_t balance = std::min<int64_t>(Bank::Balance(), 100000);
    m_MaxSessions = std::min<int>(needed, static_cast<int>(std::max<int64_t>(balance, 0) / kSessionCost));
    ClearMessageLine(0, black);
    ClearMessageLine(1, black);
    const Starflight::Font& small = Font(1);
    int x = m_Screen.Text(small, 0x50 - 0x26 * 2, 0x17, Text(kBalance), white);
    x = m_Screen.Text(small, x, 0x17, RightAligned(Bank::Balance(), 7), white);
    m_Screen.Text(small, x, 0x17, Text(kCost), white);
    x = m_Screen.Text(small, 0x50 - 0x26 * 2, 0x11, Text(kHowMany), white);
    x = m_Screen.Text(small, x, 0x11, std::to_string(m_MaxSessions), white);
    x = m_Screen.Text(small, x, 0x11, Text(kQuestion), white);
    QueueTextEntry(x, 0x11, 3, true, Ega(Colors::kBlue),
                   [this, finish](const std::string& typed)
                   {
                       uint8_t* trainee = File();
                       const uint8_t* record = g_world.data.RecordBytes(ClassIdByName("CREWMEMBER"), trainee[10]);
                       const int sessions = std::min(std::atoi(typed.c_str()), m_MaxSessions);
                       if (sessions > 0)
                           Bank::Add(-static_cast<int64_t>(kSessionCost) * sessions);
                       const int skill = trainee[kSkillsAt + m_Skill] + record[kLearning] * sessions;
                       trainee[kSkillsAt + m_Skill] =
                           static_cast<uint8_t>(std::min<int>(skill, record[kMaxSkills + m_Skill]));
                       ShowFile();
                       finish();
                   });
}

// ---------------------------------------------------------------------------
// Delete (WF3F9)

void PersonnelState::Delete()
{
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    ClearMessageLine(0, black);
    ClearMessageLine(1, black);
    uint8_t* file = File();
    if (!file)
        return;
    m_Mode = Mode::Script;
    if (file[kStatus] == 0)
    {
        MessageLine(0, 0x1A, Text(kAlreadyEmpty), white);
        QueueMessagePause(kPause);
        Queue([this, black]()
              {
                  ClearMessageLine(0, black);
                  BackToMenu();
                  return true;
              });
        return;
    }
    MessageLine(0, 0x17, Text(kDeleteThis), white);
    MessageLine(1, 7, Text(kNoYes), white);
    m_Mode = Mode::YesNo;
    Queue([this, black]()
          {
              if (m_Input.dx == 0)
                  return false;
              const bool yes = m_Input.dx > 0;
              m_Input = Input{};
              if (yes)
              {
                  // WF3E7.
                  uint8_t* gone = File();
                  WriteWord(gone + kStatus, 0);
                  std::fill(gone + kName, gone + kName + 15, 0);
                  ShowFile();
              }
              ClearMessageLine(0, black);
              ClearMessageLine(1, black);
              BackToMenu();
              return true;
          });
}

// ---------------------------------------------------------------------------

void PersonnelState::Update()
{
    if (!m_Ready)
    {
        if (IsKeyPressed(KEY_ESCAPE))
            Leave();
        return;
    }
    if (HandleGameMenu(m_Mode == Mode::Menu && !Busy()))
        return;
    ReadInput();

    if (!Busy())
    {
        switch (m_Mode)
        {
        case Mode::Menu:
        {
            const uint8_t* cursors = g_starflightData.OverlayData(kOverlay, kMenuCursors, 17);
            if (m_Input.dy != 0)
                PageFiles(m_Input.dy);
            if (m_Input.dx != 0)
            {
                const int next = std::clamp(m_Cursor + m_Input.dx, 0, static_cast<int>(cursors[0]));
                if (next != m_Cursor)
                {
                    DrawCursorBox(cursors, m_Cursor, Ega(Colors::kRed));
                    m_Cursor = next;
                    DrawCursorBox(cursors, m_Cursor, Ega(Colors::kRed));
                }
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                Choose(m_Cursor);
            }
            break;
        }
        case Mode::Race:
            if (m_Input.dy != 0)
            {
                int race = m_Race + m_Input.dy;
                race = race < 0 ? kRaces - 1 : race % kRaces;
                ShowRace(race);
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                const uint8_t* record = g_world.data.RecordBytes(ClassIdByName("CREWMEMBER"), m_Race);
                m_Screen.XorBlock(0x75, 0x24 + kBase, record[kRaceName] * 4 + 4, 9, Ega(Colors::kRed));
                ClearMessageLine(0, Ega(Colors::kBlack));
                m_Race = -1;
                TypeName(false);
            }
            break;
        case Mode::Skill:
        {
            const uint8_t* cursors = g_starflightData.OverlayData(kOverlay, kSkillCursors, 21);
            if (m_Input.dy != 0)
            {
                const int next = std::clamp(m_Skill - m_Input.dy, 0, static_cast<int>(cursors[0]));
                if (next != m_Skill)
                {
                    DrawCursorBox(cursors, m_Skill, Ega(Colors::kGrey1));
                    m_Skill = next;
                    DrawCursorBox(cursors, m_Skill, Ega(Colors::kGrey1));
                }
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                Sessions();
            }
            break;
        }
        default:
            break;
        }
    }
    RunSteps();
}
