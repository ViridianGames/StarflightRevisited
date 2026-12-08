#include "PreflightState.h"

#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "Bank.h"
#include "GameGlobals.h"

#include <algorithm>

namespace
{
    const char* kOverlay = "CHKFLIGHT-OV";

    enum TextId
    {
        kPre = 0xF217,
        kFlight = 0xF233,
        kCheck = 0xF242,
        kReportOperations = 0xF272,
        kEvaluation = 0xF297,
        kReportCrew = 0xF2AA,
        kChristen = 0xF2CA,
        kPurchaseEngines = 0xF2DE,
        kAnd = 0xF2F5,
        kReportConfiguration = 0xF32D,
        kTo = 0xF356,
        kReportDepot = 0xF374,
        kPurchaseFuel = 0xF399,
        kPressToExit = 0xF3EB,
    };

    // The day the crew's vitality last rose, PORTMENU-OV's own variable.
    const char* kHealDateVariable = "PORTMENU-OV:HEAL-DATE";
    constexpr int kHealDateAddress = 0xEA07;

    int Read24(const uint8_t* p)
    {
        return p[0] | (p[1] << 8) | (p[2] << 16);
    }
}

namespace Launch
{
    int PreflightProblems()
    {
        Starflight::DataArchive& data = g_world.data;
        int problems = 0;

        // WF40A: once read, evaluations go; evaluations waiting, a lost
        // terrain vehicle or a tow mean a visit to Operations first.
        const int evaluate = static_cast<int>(GameVariable("?EVAL"));
        if (evaluate == 0)
        {
            const int operations = FindInstanceOfClass("OPERATIONS");
            if (const int box = operations ? FindChild(operations, "BOX", 0x2D) : 0)
            {
                for (int evaluation : ChildOffsets(box))
                    data.DeleteInstance(evaluation);
            }
        }
        if (evaluate != 0 || GameVariable("?TV") == 0 || GameVariable("?RECALL") != 0)
            problems |= 1;

        // WF450: the posts the original checks (every other one, as its
        // loop steps six bytes through the three-byte pointers) must be filled.
        if (const uint8_t* posts = data.MutableInstanceBytes(FindInstanceOfClass("ASSIGN-CREW")))
        {
            for (int at = 0x11; at < 0x11 + 0x12; at += 6)
            {
                const uint8_t* crew = data.MutableInstanceBytes(Read24(posts + at));
                if (!crew || (ReadWord(crew + 0x20) & 8) == 0)
                    problems |= 2;
            }
        }

        // WF480: a name and engines.
        if (const uint8_t* ship = data.MutableInstanceBytes(FindInstanceOfClass("SHIP")))
        {
            if (ship[0x34] == 0 || ship[0x14] == 0)
                problems |= 4;
        }

        // WF4AA: Endurium in the hold.
        const int hold = FindChild(FindInstanceOfClass("SHIP"), "BOX", 0x17);
        const int elements = hold ? FindChild(hold, "BOX", 0x0A) : 0;
        const int endurium = elements ? FindChild(elements, "ELEMENT", 6) : 0;
        const uint8_t* fuel = endurium ? data.MutableInstanceBytes(endurium) : nullptr;
        if (!fuel || ReadWord(fuel + 0x0B) == 0)
            problems |= 8;
        return problems;
    }

    void Takeoff()
    {
        // WEA0B: 20 points of vitality a day for those on file, not aboard
        // and not dead, to at most 100.
        int healDate = 0;
        if (g_world.variables.Has(kHealDateVariable))
            healDate = static_cast<int>(g_world.variables.GetInt(kHealDateVariable));
        else if (const uint8_t* bytes = g_starflightData.OverlayData("PORTMENU-OV", kHealDateAddress, 2))
            healDate = ReadWord(bytes);
        const int stardate = static_cast<int>(GameVariable("STARDATE"));
        const int gain = (stardate - healDate) * 20;
        for (int offset : ChildOffsets(FindInstanceOfClass("PERSONNEL")))
        {
            uint8_t* crew = g_world.data.MutableInstanceBytes(offset);
            if (crew && (crew[0x20] & 8) == 0 && (crew[0x20] & 2) == 0)
                crew[0x1F] = static_cast<uint8_t>(std::min(100, crew[0x1F] + gain));
        }
        g_world.variables.SetInt(kHealDateVariable, stardate);

        // I-TRANS.
        Bank::Interest();
    }
}

void PreflightState::OnEnter()
{
    m_Ready = LoadStarflightArt(m_Status) && !OverlayText(kOverlay, kPre).empty();
    if (!m_Ready && m_Status.empty())
        m_Status = "The pre-flight check (CHKFLIGHT-OV) is not in this STARA.COM";
    while (GetKeyPressed() != 0)
    {
    }
    ClearSteps();
    if (!m_Ready)
        return;

    // WF1C5: the grey page.
    const int black = Ega(Colors::kBlack);
    m_Screen.Clear(Ega(Colors::kGrey1));
    m_Screen.Line(2, 1, 0x9D, 1, black);
    m_Screen.Line(2, 0xB9, 0x9D, 0xB9, black);
    m_Screen.Line(1, 0xB9, 1, 1, black);
    m_Screen.Line(0x9E, 0xB9, 0x9E, 1, black);
    int x = m_Screen.Text(Font(3), 0x13, 0xC4, OverlayText(kOverlay, kPre), black);
    m_Screen.Line(x, 0xC0, x + 2, 0xC0, black);
    x = m_Screen.Text(Font(3), x + 5, 0xC4, OverlayText(kOverlay, kFlight), black);
    m_Screen.Text(Font(3), x + 6, 0xC4, OverlayText(kOverlay, kCheck), black);
    SmallLogo(2, 0xC5, black, false);

    // WF3AD: where to report.
    const Starflight::Font& medium = Font(2);
    int y = 0xC4;
    auto next = [&](int text)
    {
        y = std::min(y - 0x14, 0xAA);
        return m_Screen.Text(medium, 6, y, OverlayText(kOverlay, text), black);
    };
    auto more = [&](int text)
    {
        y += 0x0A;
        return next(text);
    };
    const int problems = Launch::g_problems;
    if (problems & 1)
    {
        next(kReportOperations);
        more(kEvaluation);
    }
    if (problems & 2)
        next(kReportCrew);
    if (problems & 4)
    {
        next(kReportConfiguration);
        const uint8_t* ship = g_world.data.MutableInstanceBytes(FindInstanceOfClass("SHIP"));
        const int flags = (ship && ship[0x34] == 0 ? 1 : 0) + (ship && ship[0x14] == 0 ? 2 : 0) + 4;
        int after = more(kTo);
        // (.CS) for the name, then for the engines.
        if (flags & 1)
            after = m_Screen.Text(medium, after, y, OverlayText(kOverlay, kChristen), black);
        const int rest = flags & 7;
        if (rest == 6)
        {
            m_Screen.Text(medium, after, y, OverlayText(kOverlay, kPurchaseEngines), black);
        }
        else if (rest == 7)
        {
            m_Screen.Text(medium, after, y, OverlayText(kOverlay, kAnd), black);
            more(kPurchaseEngines);
        }
    }
    if (problems & 8)
    {
        next(kReportDepot);
        more(kPurchaseFuel);
    }
    MessageLine(1, 0x16, OverlayText(kOverlay, kPressToExit), black);
}

void PreflightState::Update()
{
    if (!m_Ready)
    {
        if (IsKeyPressed(KEY_ESCAPE))
            Leave();
        return;
    }
    if (HandleGameMenu(true))
        return;
    ReadInput();
    if (m_Input.any)
        Leave();
}
