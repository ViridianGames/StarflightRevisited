#include "BankState.h"

#include "../Geist/Source/StateMachine.h"
#include "../Geist/Source/Globals.h"
#include "Bank.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cstdio>

namespace
{
    const char* kOverlay = "BANK-OV";

    // The overlay's strings, by address.
    constexpr int kBankTitle = 0xF264;
    constexpr int kDateHeading = 0xF3B7;
    constexpr int kTransactionsHeading = 0xF3C6;
    constexpr int kAmountHeading = 0xF3DD;
    constexpr int kInterestRate = 0xF42D;
    constexpr int kBalanceLabel = 0xF450;
    constexpr int kPressToExit = 0xF501;
    constexpr int kDots = 0xF112; // the dotted leader's bitmap (DOTS)

    // TRIM pieces.
    constexpr int k3Right = 0;
    constexpr int k3Left = 1;
    constexpr int k3Plus = 2;
    constexpr int k2Right = 3;
    constexpr int k2Left = 4;
}

void BankState::OnEnter()
{
    if (!g_gameInProgress)
    {
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }
    m_Ready = LoadStarflightArt(m_Status) && !OverlayText(kOverlay, kBankTitle).empty() &&
              FindInstanceOfClass("BANK") != 0;
    if (!m_Ready && m_Status.empty())
        m_Status = "The bank (BANK-OV) is not in this STARA.COM";
    while (GetKeyPressed() != 0)
    {
    }
    ClearSteps();
    if (m_Ready)
        DrawBank();
}

void BankState::DrawBank()
{
    // BSCREEN: DARK, then BOFRAME in dark blue, drawn in XOR so the
    // crossing lines and corner pieces cut each other.
    m_Screen.Clear(Ega(Colors::kBlack));
    const int frame = Ega(Colors::kDarkBlue);
    for (int i = 0; i < 3; ++i)
    {
        m_Screen.Line(1 + i, 0xC4, 1 + i, 3, frame, true);
        m_Screen.Line(0x9C + i, 0xC4, 0x9C + i, 3, frame, true);
        m_Screen.Line(0x9C, 1 + i, 3, 1 + i, frame, true);
        m_Screen.Line(0x9C, 0xC4 + i, 3, 0xC4 + i, frame, true);
    }
    m_Screen.Line(5, 0xC2, 5, 0x12, frame, true);
    m_Screen.Line(0x12, 0x12, 6, 0x12, frame, true);
    m_Screen.Line(0x12, 0x11, 0x12, 5, frame, true);
    m_Screen.Line(0x99, 5, 0x13, 5, frame, true);
    m_Screen.Line(0x9A, 5, 0x9A, 0xC2, frame, true);
    m_Screen.Line(0x99, 0xC2, 6, 0xC2, frame, true);
    const int trims[][3] = {
        { 2, 0xC5, k3Left },   { 0x9B, 0xC5, k3Right }, { 2, 4, k3Right },      { 0x9B, 4, k3Left },
        { 0x12, 6, k2Right },  { 5, 0x13, k2Right },    { 0x11, 0x12, k2Right }, { 0x12, 6, k2Right },
        { 0x99, 6, k2Left },   { 0x12, 6, k2Right },    { 0x99, 0xC2, k2Right }, { 5, 0xC2, k2Left },
    };
    for (const auto& trim : trims)
        Trim(trim[0], trim[1], trim[2], frame, true);
    SmallLogo(6, 0x0F, frame, true);

    // BTITLE: the title box.
    m_Screen.Line(0x32, 0xBE, 0x32, 0xB2, frame, true);
    m_Screen.Line(0x6F, 0xBE, 0x6F, 0xB2, frame, true);
    m_Screen.Line(0x34, 0xC0, 0x6D, 0xC0, frame, true);
    m_Screen.Line(0x34, 0xB0, 0x6D, 0xB0, frame, true);
    const int corners[][2] = { { 0x32, 0xC0 }, { 0x32, 0xB2 }, { 0x6D, 0xC0 }, { 0x6D, 0xB2 } };
    for (const auto& corner : corners)
        Trim(corner[0], corner[1], k3Plus, frame, true);
    const int white = Ega(Colors::kWhite);
    m_Screen.Text(Font(3), 0x46, 0xBC, OverlayText(kOverlay, kBankTitle), white);

    // BINFO: the headings, the interest rate and the balance's label.
    const Starflight::Font& small = Font(1);
    m_Screen.Text(small, 0x13, 0xA7, OverlayText(kOverlay, kDateHeading), white);
    m_Screen.Text(small, 0x3E, 0xA7, OverlayText(kOverlay, kTransactionsHeading), white);
    m_Screen.Text(small, 0x85, 0xA7, OverlayText(kOverlay, kAmountHeading), white);
    m_Screen.Line(0x13, 0xA1, 0x21, 0xA1, white);
    m_Screen.Line(0x3E, 0xA1, 0x6C, 0xA1, white);
    m_Screen.Line(0x85, 0xA1, 0x90, 0xA1, white);
    m_Screen.Set(0x90, 0xA3, white);
    m_Screen.Text(small, 0x26, 0x2D, OverlayText(kOverlay, kInterestRate), white);
    int x = m_Screen.Text(small, 0x0F, 0x1D, OverlayText(kOverlay, kBalanceLabel), white);

    // .DOTS: a dotted leader along the text's bottom row up to 'to'.
    const uint8_t* dots = g_starflightData.OverlayData(kOverlay, kDots, 20);
    auto leader = [&](int from, int top, int to)
    {
        if (dots && to > from)
            m_Screen.Bitmap(dots, to - from, 1, from, top - 4, white);
    };
    leader(x, 0x1D, 0x77);

    // .BANK: each transaction (BMESS), then the balance.
    int line = 0;
    for (const Bank::Entry& entry : Bank::Transactions())
    {
        const int top = 0x95 - line * 10;
        ++line;
        const int year = entry.date / 300 + 4620;
        const int month = entry.date % 300 / 30 + 1;
        const int day = entry.date % 300 % 30 + 1;
        char date[24];
        std::snprintf(date, sizeof(date), "%02d-%02d-%d ", day, month, year);
        m_Screen.Text(small, 7, top, date, white);
        x = m_Screen.Text(small, 0x32, top, entry.text, white);
        leader(x, top, 0x7C);
        // .$AMT: the amount (at most 999999) and a sign after it, + for
        // money in (stored negative), - for money out.
        const int64_t shown = std::min<int64_t>(entry.amount < 0 ? -entry.amount : entry.amount, 999999);
        std::string amount = RightAligned(shown, 6);
        amount += entry.amount == 0 ? ' ' : (entry.amount < 0 ? '+' : '-');
        m_Screen.Text(small, 0x7D, top, amount, white);
    }
    m_Screen.Text(small, 0x79, 0x1D, RightAligned(Bank::BookedBalance(), 7), white);

    m_Screen.Text(small, 0x28, 0x0E, OverlayText(kOverlay, kPressToExit), white);
}

void BankState::Update()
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
    if (m_Input.trigger)
        Leave();
}
