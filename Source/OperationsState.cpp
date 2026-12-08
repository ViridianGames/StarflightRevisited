#include "OperationsState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "Bank.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>

namespace
{
    const char* kOverlay = "OP-OV";

    // Tables in the overlay.
    constexpr int kLogoAddress = 0xE4A6;       // 29 points (x, y) joined by lines: the Interstel emblem
    constexpr int kLogoPoints = 29;
    constexpr int kCursorAddress = 0xE58C;     // last item, then per item: top, x, rows, width
    constexpr int kLastNoticeAddress = 0xE8FE; // the date of the newest notice read (WE8FE)

    // The overlay's printed strings, by address (each is a print or literal
    // word, a length byte and the characters).
    enum TextId
    {
        kInterstel = 0xE5AF,
        kOperations = 0xE5C7,
        kOrbitalDivision = 0xE5E0,
        kNoticesItem = 0xE605,
        kEvaluationItem = 0xE617,
        kExitItem = 0xE62C,
        kNextPrevious = 0xE673,
        kReplayOrQuit = 0xE6A6,
        kPressToContinue = 0xE6E1,
        kPressToAbort = 0xE70C,
        kNoticesTitle = 0xE75D,
        kEvaluationTitle = 0xE7B3,
        kNoticeAborted = 0xE976,
        kEndOfNotices = 0xE9BF,
        kNoNewNotices = 0xEA6C,
        kRepeatLastNotice = 0xEA8D,
        kRepeatingLastNotice = 0xEABD,
        kRecommendation = 0xEB11,
        kDate = 0xEB30,
        kSystem = 0xEB51,
        kComma = 0xEB68,
        kOrbit = 0xEB7E,
        kName = 0xEB96,
        kEvaluationLabel = 0xEBAF,
        kNotFiled = 0xEBDD,
        kNew = 0xEBFC,
        kColonyWorlds = 0xEC0D,
        kExtremeHeat = 0xEC60,
        kExtremeCold = 0xEC74,
        kCrushingGravity = 0xEC88,
        kViolentStorms = 0xECA0,
        kLackOfOxygen = 0xECB6,
        kLackOfWater = 0xECCC,
        kDueTo = 0xED14,
        kAnd = 0xED53,
        kUnsuitable = 0xED63,
        kFined = 0xED97,
        kMus = 0xEDCB,
        kWarning = 0xEDDB,
        kSuitable = 0xEE19,
        kOptimal = 0xEE55,
        kBonus = 0xEE8C,
        kMusForThis = 0xEEBD,
        kEndOfEvaluations = 0xEF53,
        kNextEvaluation = 0xEF7A,
        kQuit = 0xEFAB,
        kSupplemental = 0xEFC6,
        kSubject = 0xEFE8,
        kSpaceToContinue = 0xF004,
        kTvSubject = 0xF047,
        kTvText = 0xF067,
        kTowSubject = 0xF12E,
        kTowText = 0xF145,
        kTowFined = 0xF23E,
        kTowMu = 0xF25E,
        kMissionSubject = 0xF276,
        kMissionText = 0xF294,
        kMissionBonus = 0xF380,
        kMissionThanks = 0xF42B,
    };
    constexpr int kAllText[] = {
        kInterstel, kOperations, kOrbitalDivision, kNoticesItem, kEvaluationItem, kExitItem, kNextPrevious,
        kReplayOrQuit, kPressToContinue, kPressToAbort, kNoticesTitle, kEvaluationTitle, kNoticeAborted,
        kEndOfNotices, kNoNewNotices, kRepeatLastNotice, kRepeatingLastNotice, kRecommendation, kDate, kSystem,
        kComma, kOrbit, kName, kEvaluationLabel, kNotFiled, kNew, kColonyWorlds, kExtremeHeat, kExtremeCold,
        kCrushingGravity, kViolentStorms, kLackOfOxygen, kLackOfWater, kDueTo, kAnd, kUnsuitable, kFined, kMus,
        kWarning, kSuitable, kOptimal, kBonus, kMusForThis, kEndOfEvaluations, kNextEvaluation, kQuit,
        kSupplemental, kSubject, kSpaceToContinue, kTvSubject, kTvText, kTowSubject, kTowText, kTowFined, kTowMu,
        kMissionSubject, kMissionText, kMissionBonus, kMissionThanks,
    };
    // Why a planet failed, one per problem bit (the original's BAD-PLAN case).
    constexpr int kProblems[] = { kExtremeHeat, kExtremeCold, kCrushingGravity, kViolentStorms, kLackOfOxygen,
                                  kLackOfWater };

    std::map<int, std::string> g_text;

    // The original's named colours, by number (BLACK 0 ... WHITE 15).
    constexpr int kBlack = 0x00;
    constexpr int kDarkBlue = 0x01;
    constexpr int kBrown = 0x06;
    constexpr int kBlue = 0x09;
    constexpr int kLightBlue = 0x0B;

    int Ega(int named)
    {
        return g_starflightData.EgaFromColorIndex(named);
    }

    // Species of the two boxes in the OPERATIONS instance.
    constexpr int kNoticeBox = 0x1C;
    constexpr int kEvaluationBox = 0x2D;

    // The text window: 38 columns of the small font, rows 7 pixels apart,
    // new text typed on row 21 and scrolled up.
    constexpr int kColumns = 0x26;
    constexpr int kBottomRow = 0x15;
    constexpr int kSeparatorY = 0x1D;

    // A notice paragraph stays up for this long per byte of its text,
    // unless the player presses on (the last one does not wait).
    constexpr double kSecondsPerByte = 0.3;

    // The two message lines above the menu bar; negative lines are higher up.
    int MessageY(int line)
    {
        return 0x17 - line * 6;
    }

    int Font1Width(const std::string& text)
    {
        int width = 0;
        for (char c : text)
        {
            if (const Starflight::Glyph* glyph = g_starflightArt.GetFont(1).Find(c))
                width += glyph->advance;
        }
        return width;
    }

    // The original's word splitter: words end at single spaces, so two
    // spaces in a row make an empty word.
    std::vector<std::string> Words(const std::string& text)
    {
        std::vector<std::string> words;
        size_t start = 0;
        for (;;)
        {
            const size_t space = text.find(' ', start);
            if (space == std::string::npos)
            {
                words.push_back(text.substr(start));
                break;
            }
            words.push_back(text.substr(start, space - start));
            start = space + 1;
        }
        return words;
    }

    int Unsigned16(const uint8_t* bytes)
    {
        return bytes[0] | (bytes[1] << 8);
    }

    int Signed16(const uint8_t* bytes)
    {
        return static_cast<int16_t>(Unsigned16(bytes));
    }

    // The overlay's own variable, kept with the game as the original keeps
    // it inside the overlay's file.
    const char* kLastNoticeVariable = "OP-OV:LAST-NOTICE";

    int LastNoticeRead()
    {
        if (g_world.variables.Has(kLastNoticeVariable))
            return static_cast<int>(g_world.variables.GetInt(kLastNoticeVariable));
        const uint8_t* bytes = g_starflightData.OverlayData(kOverlay, kLastNoticeAddress, 2);
        return bytes ? Signed16(bytes) : -1;
    }

    int ChildOfClass(const Starflight::DataArchive& data, int parent, const std::string& className, int species)
    {
        for (int child : data.Children(parent))
        {
            const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(child)];
            if (data.ClassName(node.classId) == className && (species < 0 || node.species == species))
                return child;
        }
        return -1;
    }

    int FindOperations(const Starflight::DataArchive& data)
    {
        const std::vector<Starflight::InstanceNode>& nodes = data.Instances();
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            if (data.ClassName(nodes[i].classId) == "OPERATIONS")
                return static_cast<int>(i);
        }
        return -1;
    }
}

void OperationsState::Init(const std::string& /*configfile*/)
{
}

void OperationsState::Shutdown()
{
}

bool OperationsState::LoadText()
{
    g_text.clear();
    for (int address : kAllText)
    {
        const uint8_t* length = g_starflightData.OverlayData(kOverlay, address + 2, 1);
        const uint8_t* chars = length ? g_starflightData.OverlayData(kOverlay, address + 3, *length) : nullptr;
        if (!chars)
            return false;
        g_text[address].assign(reinterpret_cast<const char*>(chars), *length);
    }
    return true;
}

std::string OperationsState::Text(int address) const
{
    const auto found = g_text.find(address);
    return found == g_text.end() ? std::string() : found->second;
}

void OperationsState::OnEnter()
{
    if (!g_gameInProgress)
    {
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }
    if (!m_Ready)
    {
        m_Ready = LoadStarflightArt(m_Status) && LoadText() &&
                  g_starflightData.OverlayData(kOverlay, kLogoAddress, kLogoPoints * 2) &&
                  g_starflightData.OverlayData(kOverlay, kCursorAddress, 13);
        if (!m_Ready && m_Status.empty())
            m_Status = "Operations (OP-OV) is not in this STARA.COM";
    }
    while (GetKeyPressed() != 0)
    {
    }
    m_Steps.clear();
    m_Then.clear();
    if (!m_Ready)
        return;

    DrawRoom();
    m_Mode = Mode::Menu;

    // Back from a mission with planets to evaluate: the original waits a
    // second and opens the evaluations itself.
    if (GameVariable("?>OP") != 0)
    {
        m_Mode = Mode::Script;
        const double start = GetTime();
        Queue([start]() { return GetTime() - start >= 1.0; });
        Queue([this]()
              {
                  StartEvaluation();
                  return true;
              });
    }
}

void OperationsState::OnExit()
{
}

void OperationsState::DrawRoom()
{
    // WE50E: the light blue panel, its dark blue frame and menu bar, and
    // the emblem in brown.
    m_Background = Ega(kLightBlue);
    m_Screen.Clear(m_Background);
    const int frame = Ega(kDarkBlue);
    m_Screen.Line(2, 1, 0x9D, 1, frame);
    m_Screen.Line(2, 0x0B, 0x9D, 0x0B, frame);
    m_Screen.Line(2, 0xC6, 0x9D, 0xC6, frame);
    m_Screen.Line(1, 0xC6, 1, 1, frame);
    m_Screen.Line(0x9E, 0xC6, 0x9E, 1, frame);
    m_Screen.Line(0x36, 2, 0x36, 0x0A, frame);
    m_Screen.Line(0x77, 2, 0x77, 0x0A, frame);

    const uint8_t* logo = g_starflightData.OverlayData(kOverlay, kLogoAddress, kLogoPoints * 2);
    for (int i = 0; i + 1 < kLogoPoints; ++i)
        m_Screen.Line(logo[i * 2], logo[i * 2 + 1], logo[i * 2 + 2], logo[i * 2 + 3], Ega(kBrown));

    // WE5F7: the menu; WE59B: the titles.
    const Starflight::Font& small = g_starflightArt.GetFont(1);
    const int black = Ega(kBlack);
    m_Screen.Text(small, 0x0D, 8, Text(kNoticesItem), black);
    m_Screen.Text(small, 0x42, 8, Text(kEvaluationItem), black);
    m_Screen.Text(small, 0x83, 8, Text(kExitItem), black);
    m_Screen.Text(g_starflightArt.GetFont(3), 0x3A, 0xB3, Text(kInterstel), black);
    m_Screen.Text(g_starflightArt.GetFont(2), 0x36, 0x3C, Text(kOperations), black);
    m_Screen.Text(small, 0x31, 0x28, Text(kOrbitalDivision), black);

    m_Cursor = static_cast<int>(GameVariable("?>OP"));
    const uint8_t* cursors = g_starflightData.OverlayData(kOverlay, kCursorAddress, 13);
    m_Cursor = std::clamp(m_Cursor, 0, static_cast<int>(cursors[0]));
    DrawCursor(m_Cursor);
}

void OperationsState::DrawCursor(int item)
{
    // BLD-CRS: the item's box XORed with the cursor colour, so drawing it
    // twice takes it away.
    const uint8_t* entry = g_starflightData.OverlayData(kOverlay, kCursorAddress + 1 + item * 4, 4);
    m_Screen.XorBlock(entry[1], entry[0], entry[3], entry[2], Ega(kBlue));
}

void OperationsState::MoveCursor(int dx)
{
    // SET-CRS: stays on the bar's items.
    const int last = *g_starflightData.OverlayData(kOverlay, kCursorAddress, 1);
    const int next = std::clamp(m_Cursor + dx, 0, last);
    if (next == m_Cursor)
        return;
    DrawCursor(m_Cursor);
    m_Cursor = next;
    DrawCursor(m_Cursor);
}

void OperationsState::Choose(int item)
{
    if (item == 0)
    {
        m_Mode = Mode::Script;
        StartNotices();
    }
    else if (item == 1)
    {
        m_Mode = Mode::Script;
        StartEvaluation();
    }
    else
    {
        Leave();
    }
}

void OperationsState::Leave()
{
    g_StateMachine->MakeStateTransition(STATE_STARPORTSTATE);
}

void OperationsState::ClearMessageLine(int line)
{
    const int y = MessageY(line);
    m_Screen.Fill(2, y - 5, 0x9D, y, m_Background);
}

void OperationsState::Message(int line, const std::string& text)
{
    // CMESS centres on the text's length in small-font characters.
    const int x = 0x50 - static_cast<int>(text.size()) * 2;
    m_Screen.Text(g_starflightArt.GetFont(1), x, MessageY(line), text, Ega(kBlack));
}

void OperationsState::ClearWindow(const std::string& title, bool withDate, int right)
{
    // WE735 and WE78B: blank the window and title it.
    const int left = right == 0x9D ? 2 : 3;
    m_Screen.Fill(left, 0x0C, right, 0xC5, m_Background);
    m_Screen.Text(g_starflightArt.GetFont(2), 3, 0xC3, title, Ega(kBlack));
    if (withDate)
        m_Screen.Text(g_starflightArt.GetFont(1), 0x2D, 0xC1, DateText(static_cast<int>(GameVariable("STARDATE"))),
                      Ega(kBlack));
}

std::string OperationsState::DateText(int date) const
{
    // DATE$>ADR: ten months of thirty days, years from 4620.
    const int year = date / 300 + 4620;
    const int month = date % 300 / 30 + 1;
    const int day = date % 300 % 30 + 1;
    char text[16];
    std::snprintf(text, sizeof(text), "%02d-%02d-%d", day, month, year);
    return text;
}

// ---------------------------------------------------------------------------
// Steps

void OperationsState::Queue(Step step)
{
    m_Then.push_back(std::move(step));
}

void OperationsState::RunSteps()
{
    // Steps queued from outside a step go to the end; steps queued by a
    // running step go right after it.
    for (Step& step : m_Then)
        m_Steps.push_back(std::move(step));
    m_Then.clear();

    while (!m_Steps.empty())
    {
        Step step = m_Steps.front();
        if (!step())
        {
            // Not finished: anything it queued meanwhile still waits for it.
            for (auto it = m_Then.rbegin(); it != m_Then.rend(); ++it)
                m_Steps.insert(m_Steps.begin() + 1, std::move(*it));
            m_Then.clear();
            return;
        }
        m_Steps.pop_front();
        for (auto it = m_Then.rbegin(); it != m_Then.rend(); ++it)
            m_Steps.push_front(std::move(*it));
        m_Then.clear();
    }
    if (m_Mode == Mode::Script)
        m_Mode = Mode::Menu;
}

void OperationsState::QueueScroll()
{
    // WE866: the window's text moves up a row, a pixel at a time.
    auto count = std::make_shared<int>(0);
    Queue([this, count]()
          {
              m_Screen.CopyBlock(0, 0xB4, 0xA0, 0x1A, 0, 0xB5);
              return ++*count >= 7;
          });
}

void OperationsState::QueueTyped(const std::string& text, int indent)
{
    // WE8D4: types the text on the bottom row of the window, scrolling up
    // whenever a word does not fit, then scrolls once more.
    int column = indent * 3;
    for (const std::string& word : Words(text))
    {
        if (!word.empty())
        {
            if (static_cast<int>(word.size()) + column >= kColumns)
            {
                QueueScroll();
                column = 0;
            }
            const int x = column * 4 + 4;
            Queue([this, word, x]()
                  {
                      m_Screen.Text(g_starflightArt.GetFont(1), x, 0xB4 - kBottomRow * 7, word, Ega(kBlack));
                      return true;
                  });
            column += static_cast<int>(word.size());
        }
        column += 1;
    }
    QueueScroll();
}

void OperationsState::SetTextCursor(int column, int row)
{
    // WE81C.
    m_Column = column;
    m_Row = row;
    m_TextX = column * 4 + 4;
}

void OperationsState::NewLine()
{
    // WE842.
    SetTextCursor(0, m_Row + 1);
}

void OperationsState::TypeWrapped(const std::string& text)
{
    // WEC30: words wrap to the next row; nothing scrolls. As in the
    // original, a word that wraps does not count its space.
    for (const std::string& word : Words(text))
    {
        const int length = static_cast<int>(word.size());
        if (length + m_Column < kColumns)
        {
            m_Column += length + 1;
        }
        else
        {
            NewLine();
            m_Column += length;
        }
        m_TextX = m_Screen.Text(g_starflightArt.GetFont(1), m_TextX, 0xB4 - m_Row * 7, word, Ega(kBlack));
        m_TextX += Font1Width(" ");
    }
}

// ---------------------------------------------------------------------------
// Notices

void OperationsState::ReadNotices()
{
    m_Notices.clear();
    const Starflight::DataArchive& data = g_world.data;
    const int operations = FindOperations(data);
    const int box = operations < 0 ? -1 : ChildOfClass(data, operations, "BOX", kNoticeBox);
    if (box < 0)
        return;
    for (int child : data.Children(box))
    {
        const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(child)];
        const uint8_t* bytes = data.InstanceBytes(node);
        if (!bytes || data.InstanceSize(node) < 12)
            continue;
        Notice notice;
        notice.date = Signed16(bytes + 0x0A);
        for (int part : data.Children(child))
        {
            const Starflight::InstanceNode& string = data.Instances()[static_cast<size_t>(part)];
            const uint8_t* stringBytes = data.InstanceBytes(string);
            notice.paragraphs.push_back(data.StringText(string.offset));
            notice.byteCounts.push_back(stringBytes ? stringBytes[0x0B] : 0);
        }
        m_Notices.push_back(notice);
    }
}

bool OperationsState::NoticeAvailable(int index) const
{
    // WE902: posted on or before today.
    return GameVariable("STARDATE") >= m_Notices[static_cast<size_t>(index)].date;
}

void OperationsState::StartNotices()
{
    ClearWindow(Text(kNoticesTitle), true, 0x9D);
    ReadNotices();
    if (m_Notices.empty())
    {
        m_Mode = Mode::Menu;
        return;
    }

    // The first notice newer than the last one read.
    const int last = LastNoticeRead();
    const int count = static_cast<int>(m_Notices.size());
    int index = 0;
    while (index < count && m_Notices[static_cast<size_t>(index)].date <= last)
        ++index;
    if (index == count)
        index = 0;
    m_Notice = index;

    if (!NoticeAvailable(index))
    {
        m_Screen.Text(g_starflightArt.GetFont(1), 0x50 - 0x0E * 2, MessageY(-14), Text(kNoNewNotices), Ega(kBlack));
        m_Screen.Text(g_starflightArt.GetFont(1), 0x50 - 0x1A * 2, MessageY(-13), Text(kRepeatLastNotice),
                      Ega(kBlack));
        m_Mode = Mode::RepeatAsk;
        return;
    }
    ShowNotice(index);
}

void OperationsState::ShowNotice(int index)
{
    // WE912.
    m_Mode = Mode::Script;
    Queue([this]()
          {
              ClearMessageLine(0);
              ClearMessageLine(1);
              m_Screen.Text(g_starflightArt.GetFont(1), 0x50 - 0x1A * 2, MessageY(0), Text(kPressToContinue),
                            Ega(kBlack));
              m_Screen.Text(g_starflightArt.GetFont(1), 0x50 - 0x21 * 2, MessageY(1), Text(kPressToAbort),
                            Ega(kBlack));
              m_Screen.Line(1, kSeparatorY, 0x9E, kSeparatorY, Ega(kDarkBlue));
              return true;
          });
    QueueScroll();
    QueueTyped(DateText(m_Notices[static_cast<size_t>(index)].date), 0);
    Queue([this, index]()
          {
              QueueParagraph(index, 0);
              return true;
          });
}

void OperationsState::QueueParagraph(int index, int paragraph)
{
    const Notice& notice = m_Notices[static_cast<size_t>(index)];
    if (paragraph >= static_cast<int>(notice.paragraphs.size()))
    {
        FinishNotice(index);
        return;
    }
    QueueTyped(notice.paragraphs[static_cast<size_t>(paragraph)], 1);

    const bool last = paragraph + 1 == static_cast<int>(notice.paragraphs.size());
    const double wait = last ? 0.0 : notice.byteCounts[static_cast<size_t>(paragraph)] * kSecondsPerByte;
    auto deadline = std::make_shared<double>(-1.0);
    Queue([this, index, paragraph, wait, deadline]()
          {
              if (*deadline < 0.0)
                  *deadline = GetTime() + wait;
              if (m_Input.quit)
              {
                  m_Input.quit = false;
                  QueueTyped(Text(kNoticeAborted), 13);
                  FinishNotice(index);
                  return true;
              }
              if (GetTime() > *deadline || m_Input.trigger)
              {
                  m_Input.trigger = false;
                  QueueParagraph(index, paragraph + 1);
                  return true;
              }
              return false;
          });
}

void OperationsState::FinishNotice(int index)
{
    Queue([this, index]()
          {
              const int date = m_Notices[static_cast<size_t>(index)].date;
              g_world.variables.SetInt(kLastNoticeVariable, std::max(LastNoticeRead(), date));
              m_Screen.Line(1, kSeparatorY, 0x9E, kSeparatorY, Ega(kDarkBlue));
              const bool more = index + 1 < static_cast<int>(m_Notices.size()) && NoticeAvailable(index + 1);
              if (!more)
              {
                  QueueScroll();
                  QueueTyped(Text(kEndOfNotices), 13);
              }
              Queue([this]()
                    {
                        ClearMessageLine(0);
                        ClearMessageLine(1);
                        m_Screen.Text(g_starflightArt.GetFont(1), 0x50 - 0x23 * 2, MessageY(0), Text(kNextPrevious),
                                      Ega(kBlack));
                        m_Screen.Text(g_starflightArt.GetFont(1), 0x50 - 0x25 * 2, MessageY(1), Text(kReplayOrQuit),
                                      Ega(kBlack));
                        m_Mode = Mode::Notices;
                        return true;
                    });
              return true;
          });
}

void OperationsState::LeaveNotices()
{
    ClearWindow(Text(kNoticesTitle), true, 0x9D);
    ClearMessageLine(0);
    ClearMessageLine(1);
    m_Mode = Mode::Menu;
}

// ---------------------------------------------------------------------------
// Evaluations

void OperationsState::QueueSupplemental(int subject, int body, std::function<void()> after)
{
    // WEFBC and the subject's own words; then the original settles the
    // account (WF02B) and waits for a key.
    Queue([this, subject, body, after]()
          {
              ClearWindow(Text(kEvaluationTitle), false, 0x9C);
              const Starflight::Font& small = g_starflightArt.GetFont(1);
              m_Screen.Text(small, 4, 0xAC, Text(kSupplemental), Ega(kBlack));
              int x = m_Screen.Text(small, 4, 0xA4, Text(kSubject), Ega(kBlack));
              m_Screen.Text(small, x, 0xA4, Text(subject), Ega(kBlack));
              SetTextCursor(0, 6);
              TypeWrapped(Text(body));
              after();
              ClearMessageLine(0);
              m_Screen.Text(small, 0x50 - 0x1A * 2, MessageY(0), Text(kSpaceToContinue), Ega(kBlack));
              return true;
          });
    Queue([this]()
          {
              if (!m_Input.any)
                  return false;
              m_Input = Input{};
              return true;
          });
}

void OperationsState::StartEvaluation()
{
    // WF47A.
    ClearWindow(Text(kEvaluationTitle), false, 0x9C);
    SetGameVariable("?EVAL", 0);
    SetGameVariable("?>OP", 0);

    // WF02B: each fine is booked with the bank as a FINE.
    if (GameVariable("?TV") == 0)
    {
        QueueSupplemental(kTvSubject, kTvText,
                          []()
                          {
                              Bank::Charge(-10000, Bank::kFine);
                              SetGameVariable("?TV", 1);
                          });
    }
    if (GameVariable("?RECALL") != 0)
    {
        QueueSupplemental(kTowSubject, kTowText,
                          [this]()
                          {
                              NewLine();
                              TypeWrapped(Text(kTowFined));
                              m_TextX += Font1Width(" ");
                              const std::string fine = std::to_string(GameVariable("TOWFINE")) + " ";
                              m_TextX = m_Screen.Text(g_starflightArt.GetFont(1), m_TextX, 0xB4 - m_Row * 7, fine,
                                                      Ega(kBlack));
                              m_Screen.Text(g_starflightArt.GetFont(1), m_TextX, 0xB4 - m_Row * 7, Text(kTowMu),
                                            Ega(kBlack));
                              Bank::Charge(-GameVariable("TOWFINE"), Bank::kFine);
                              SetGameVariable("?RECALL", 0);
                          });
    }
    if (GameVariable("WMSG") != 0)
    {
        QueueSupplemental(kMissionSubject, kMissionText,
                          [this]()
                          {
                              NewLine();
                              TypeWrapped(Text(kMissionBonus));
                              NewLine();
                              TypeWrapped(Text(kMissionThanks));
                              SetGameVariable("WMSG", 0);
                          });
    }

    Queue([this]()
          {
              m_Evaluations.clear();
              m_BoxCount = 0;
              const Starflight::DataArchive& data = g_world.data;
              const int operations = FindOperations(data);
              const int box = operations < 0 ? -1 : ChildOfClass(data, operations, "BOX", kEvaluationBox);
              if (box >= 0)
              {
                  const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(box)];
                  const uint8_t* bytes = data.InstanceBytes(node);
                  if (bytes)
                      m_BoxCount = Unsigned16(bytes + 0x0B);
                  for (int child : data.Children(box))
                      m_Evaluations.push_back(child);
              }
              if (!m_Evaluations.empty())
              {
                  ShowEvaluation(0);
                  return true;
              }

              // WEBC1.
              ClearWindow(Text(kEvaluationTitle), false, 0x9C);
              const Starflight::Font& small = g_starflightArt.GetFont(1);
              const bool fresh = m_BoxCount > 0;
              int x = m_Screen.Text(small, 0x22 - (fresh ? 8 : 0), 0x64, Text(kNotFiled), Ega(kBlack));
              if (fresh)
                  m_Screen.Text(small, x, 0x64, Text(kNew), Ega(kBlack));
              m_Screen.Text(small, 0x18, 0x5C, Text(kColonyWorlds), Ega(kBlack));
              return true;
          });
}

void OperationsState::ShowEvaluation(int index)
{
    // WF450's loop: WE78B, WEB09, WEF37, then a key.
    const Starflight::DataArchive& data = g_world.data;
    const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(m_Evaluations[static_cast<size_t>(index)])];
    const uint8_t* bytes = data.InstanceBytes(node);
    if (!bytes || data.InstanceSize(node) < 0x24)
        return;
    const bool last = index + 1 == static_cast<int>(m_Evaluations.size());

    ClearWindow(Text(kEvaluationTitle), false, 0x9C);
    const Starflight::Font& small = g_starflightArt.GetFont(1);
    const int black = Ega(kBlack);
    int x = m_Screen.Text(small, 4, 0xAC, Text(kRecommendation), black);
    m_Screen.Text(small, x, 0xAC, std::to_string(Unsigned16(bytes + 0x11)) + " ", black);
    x = m_Screen.Text(small, 4, 0xA4, Text(kDate), black);
    m_Screen.Text(small, x, 0xA4, DateText(Unsigned16(bytes + 0x0B)), black);
    x = m_Screen.Text(small, 4, 0x9C, Text(kSystem), black);
    x = m_Screen.Text(small, x, 0x9C, std::to_string(Signed16(bytes + 0x0D) / 8), black);
    x = m_Screen.Text(small, x, 0x9C, Text(kComma), black);
    m_Screen.Text(small, x, 0x9C, std::to_string(Signed16(bytes + 0x0F) / 8) + " ", black);
    x = m_Screen.Text(small, 4, 0x94, Text(kOrbit), black);
    m_Screen.Text(small, x, 0x94, std::to_string(bytes[0x13]) + " ", black);
    x = m_Screen.Text(small, 4, 0x8C, Text(kName), black);
    m_Screen.Text(small, x, 0x8C, std::string(reinterpret_cast<const char*>(bytes + 0x15), 15), black);
    m_Screen.Text(small, 4, 0x7A, Text(kEvaluationLabel), black);

    // WEF37: why it failed, or what it earned.
    const int value = bytes[0x0A];
    const int problems = bytes[0x14];
    SetTextCursor(0, 0x0B);
    if (problems != 0)
    {
        // WED0C.
        TypeWrapped(Text(kDueTo));
        int setBits = 0;
        for (int bit = 0; bit < 8; ++bit)
            setBits += (problems >> bit) & 1;
        for (int i = 1; i < 7; ++i)
        {
            if ((problems & (1 << (i - 1))) == 0)
                continue;
            if ((1 << i) >= problems && setBits > 1)
                TypeWrapped(Text(kAnd));
            TypeWrapped(Text(kProblems[i - 1]));
        }
        TypeWrapped(Text(kUnsuitable));
        TypeWrapped(Text(kFined));
        TypeWrapped(std::to_string(std::max(value * 1000, 100)));
        TypeWrapped(Text(kMus));
        if (value == 0)
            TypeWrapped(Text(kWarning));
    }
    else
    {
        // WEEE3. (An optimal planet also plays a fanfare in the original.)
        TypeWrapped(Text(value > 0x28 ? kOptimal : kSuitable));
        TypeWrapped(Text(kBonus));
        TypeWrapped(std::to_string(value * 1000));
        TypeWrapped(Text(kMusForThis));
    }
    if (last)
    {
        NewLine();
        NewLine();
        TypeWrapped(Text(kEndOfEvaluations));
        return;
    }
    ClearMessageLine(0);
    ClearMessageLine(1);
    Message(0, Text(kNextEvaluation));
    m_Screen.Text(small, 0x50 - 9 * 2, MessageY(1), Text(kQuit), black);

    m_Mode = Mode::Script;
    Queue([this, index]()
          {
              if (!m_Input.trigger && !m_Input.quit)
                  return false;
              const bool quit = m_Input.quit;
              m_Input = Input{};
              if (!quit)
                  ShowEvaluation(index + 1);
              return true;
          });
}

// ---------------------------------------------------------------------------

void OperationsState::ReadInput()
{
    // XYSCAN: the arrows move; left and right also mean "quit" (the
    // original's prompts show them as the quit key); any other key is the
    // trigger. Esc and Backspace quit too.
    m_Input = Input{};
    auto pressed = [](int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); };
    m_Input.dx = (pressed(KEY_RIGHT) ? 1 : 0) - (pressed(KEY_LEFT) ? 1 : 0);
    m_Input.dy = (pressed(KEY_UP) ? 1 : 0) - (pressed(KEY_DOWN) ? 1 : 0);
    m_Input.quit = m_Input.dx != 0 || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE);
    for (int key = GetKeyPressed(); key != 0; key = GetKeyPressed())
    {
        m_Input.any = true;
        const bool arrow = key == KEY_LEFT || key == KEY_RIGHT || key == KEY_UP || key == KEY_DOWN;
        const bool function = key >= KEY_F1 && key <= KEY_F12;
        if (!arrow && !function && key != KEY_ESCAPE && key != KEY_BACKSPACE)
            m_Input.trigger = true;
    }
    m_Input.any = m_Input.any || m_Input.dx != 0 || m_Input.dy != 0;
}

void OperationsState::Update()
{
    if (!m_Ready)
    {
        if (IsKeyPressed(KEY_ESCAPE))
            g_StateMachine->MakeStateTransition(STATE_STARPORTSTATE);
        return;
    }

    if (m_Menu.IsOpen())
    {
        const GameMenu::Result result = m_Menu.Update();
        if (result == GameMenu::Result::Loaded)
        {
            // The loaded game resumes at the starport.
            g_StateMachine->MakeStateTransition(STATE_STARPORTSTATE);
        }
        else if (result == GameMenu::Result::QuitToMenu)
        {
            g_gameInProgress = false;
            g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        }
        return;
    }

    ReadInput();

    switch (m_Mode)
    {
    case Mode::Menu:
        if (IsKeyPressed(KEY_ESCAPE))
        {
            m_Menu.Open();
            return;
        }
        if (HandleQuickKeys(m_MenuMessage))
        {
            g_StateMachine->MakeStateTransition(STATE_STARPORTSTATE);
            return;
        }
        if (IsKeyPressed(KEY_F5) || IsKeyPressed(KEY_F9))
            m_MenuMessageTime = GetTime();
        if (m_Input.dx != 0)
            MoveCursor(m_Input.dx);
        if (m_Input.trigger)
        {
            m_Input = Input{};
            Choose(m_Cursor);
        }
        break;
    case Mode::Notices:
        if (m_Input.quit)
        {
            LeaveNotices();
        }
        else if (m_Input.dy > 0)
        {
            if (m_Notice > 0)
            {
                ClearWindow(Text(kNoticesTitle), true, 0x9D);
                ShowNotice(--m_Notice);
            }
        }
        else if (m_Input.dy < 0)
        {
            if (m_Notice + 1 < static_cast<int>(m_Notices.size()) && NoticeAvailable(m_Notice + 1))
                ShowNotice(++m_Notice);
        }
        else if (m_Input.trigger)
        {
            ClearWindow(Text(kNoticesTitle), true, 0x9D);
            ShowNotice(m_Notice);
        }
        m_Input = Input{};
        break;
    case Mode::RepeatAsk:
        if (m_Input.dx > 0)
        {
            const int count = static_cast<int>(m_Notices.size());
            m_Notice = (m_Notice + count - 1) % count;
            m_Mode = Mode::Script;
            QueueTyped(Text(kRepeatingLastNotice), 9);
            ShowNotice(m_Notice);
        }
        else if (m_Input.dx < 0)
        {
            LeaveNotices();
        }
        m_Input = Input{};
        break;
    case Mode::Script:
        break;
    }

    RunSteps();
}

void OperationsState::Draw()
{
    ClearBackground(BLACK);
    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    if (!m_Ready)
    {
        DrawOutlinedText(g_font, m_Status, Vector2{ 8.0f, 40.0f }, g_fontDrawSize, 1, RED);
        DrawOutlinedText(g_smallFont, "ESC: back", Vector2{ 8.0f, screenH - 16.0f }, g_smallFontDrawSize, 1,
                         LIGHTGRAY);
        return;
    }

    // Placed as the starport and the title picture are.
    const float top = std::floor((screenH - 200.0f) * 0.5f) - 10.0f;
    m_Screen.Draw(Vector2{ std::floor((screenW - 320.0f) * 0.5f), top });

    std::string help;
    if (m_Mode == Mode::Menu)
        help = "Left/Right: choose   Space: select   Esc: game menu";
    else if (m_Mode == Mode::Notices)
        help = "Up/Down: notices   Space: replay   Left/Right: done";
    else if (m_Mode == Mode::RepeatAsk)
        help = "Left: no   Right: yes";
    else
        help = "Space: go on   Left/Right: stop";
    const float helpWidth = MeasureTextEx(*g_smallFont, help.c_str(), g_smallFontDrawSize, 1).x;
    DrawOutlinedText(g_smallFont, help, Vector2{ std::floor((screenW - helpWidth) * 0.5f), screenH - 12.0f },
                     g_smallFontDrawSize, 1, DARKGRAY);

    if (!m_MenuMessage.empty() && GetTime() - m_MenuMessageTime < 3.0)
    {
        const float width = MeasureTextEx(*g_font, m_MenuMessage.c_str(), g_fontDrawSize, 1).x;
        DrawOutlinedText(g_font, m_MenuMessage, Vector2{ std::floor((screenW - width) * 0.5f), top + 200.0f + 8.0f },
                         g_fontDrawSize, 1, Color{ 85, 255, 255, 255 });
    }

    m_Menu.Draw();
}
