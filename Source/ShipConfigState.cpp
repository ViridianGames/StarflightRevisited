#include "ShipConfigState.h"

#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "Bank.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cstring>
#include <memory>

namespace
{
    const char* kOverlay = "CONFIG-OV";
    const char* kGraphics = "SHIPGRPH-OV";

    // CONFIG-OV strings.
    enum TextId
    {
        kClass = 0xEA8F,
        kNone = 0xEA9E,
        kNoPodBays = 0xEDE6,
        kArmorWarning1 = 0xEEAC,
        kArmorWarning2 = 0xEEDE,
        kDeEquipFirst = 0xEFEE,
        kPodNotEmpty = 0xF0BD,
        kRepairCost = 0xF294,
        kMu = 0xF2B9,
        kShallWeRepair = 0xF2CF,
        kNoRepairs = 0xF392,
        kType = 0xF3B8,
        kShipNameIss = 0xF3C1,
        kShipIsNamed = 0xF3DD,
        kNew = 0xF423,
        kSpace = 0xF437,
    };
    // SHIPGRPH-OV strings.
    enum GraphicsTextId
    {
        kPoint = 0xEF74,
        kMeters = 0xEF7C,
        kYourBalance = 0xF1EE,
        kBalanceMu = 0xF212,
        kShip = 0xF2EF,
        kConfiguration = 0xF2FC,
        kPodsLabel = 0xF31A,
        kPodsValue = 0xF331,
        kEnginesLabel = 0xF347,
        kEnginesValue = 0xF359,
        kShieldingLabel = 0xF36D,
        kShieldsValue = 0xF381,
        kArmorLabel = 0xF395,
        kArmorValue = 0xF3A5,
        kMissileLabel = 0xF3B9,
        kMissilesValue = 0xF3D4,
        kLaserLabel = 0xF3E8,
        kLasersValue = 0xF3FF,
        kClassLabel = 0xF42B,
        kDots = 0xF43E,
        kBuy = 0xF44E,
        kSell = 0xF45C,
        kRepairItem = 0xF46B,
        kNameItem = 0xF47C,
        kExit = 0xF48B,
        kMass = 0xF49C,
        kAcceleration = 0xF4B7,
        kEndurium = 0xF4D5,
    };
    // MISC-OV: "[ QUIT ]" and "INSUFFICIENT FUNDS".
    constexpr int kQuit = 0xF1F7;
    constexpr int kInsufficient = 0xF210;

    // Tables.
    constexpr int kBarCursors = 0xEA33;   // BUY SELL REPAIR NAME EXIT
    constexpr int kPartCursors = 0xEA4A;  // pods, engines, shields, armor, missiles, lasers
    constexpr int kPrices = 0xEB81;       // 5 parts x 5 classes (class 5 first), hundreds of MU
    constexpr int kPictureUpper = 0xED6F; // the ship's parts, in SHIPGRPH-OV
    constexpr int kPictureLower = 0xEDB5;
    constexpr int kPictureMiddle = 0xEDFB;
    constexpr int kPictureNose = 0xEE2F;
    constexpr int kPodBitmap = 0xEE53;
    constexpr int kMissileUpper = 0xF11C;
    constexpr int kMissileLower = 0xF122;
    constexpr int kLaserBitmap = 0xF128;

    // SHIP fields.
    constexpr int kArmor = 0x11;
    constexpr int kEngine = 0x13;
    constexpr int kSensors = 0x15;
    constexpr int kCommunications = 0x17;
    constexpr int kShield = 0x19;
    constexpr int kMissile = 0x1B;
    constexpr int kLaser = 0x1D;
    constexpr int kPods = 0x1F;
    constexpr int kAccelerationAt = 0x25;
    constexpr int kMassAt = 0x27;
    constexpr int kRepairState = 0x29;
    constexpr int kShieldPoints = 0x30; // SCNT
    constexpr int kArmorPoints = 0x32;  // ACNT
    constexpr int kName = 0x34;
    constexpr int kFreeCargo = 0x43;

    constexpr int kPodPrice = 500;
    constexpr int kPodVolume = 500; // tenths of a cubic meter
    constexpr int kMaxPods = 16;
    constexpr double kPause = 2.5; // WEB5B

    int Bits(int value)
    {
        int count = 0;
        for (int bit = 0; bit < 16; ++bit)
            count += (value >> bit) & 1;
        return count;
    }
}

std::string ShipConfigState::Text(int address) const
{
    return OverlayText(kOverlay, address);
}

std::string ShipConfigState::GraphicsText(int address) const
{
    return OverlayText(kGraphics, address);
}

uint8_t* ShipConfigState::Ship()
{
    return g_world.data.MutableInstanceBytes(FindInstanceOfClass("SHIP"));
}

int ShipConfigState::Part(int part) const
{
    // (PARTADDR).
    switch (part)
    {
    case 1:
        return kEngine;
    case 2:
        return kShield;
    case 3:
        return kArmor;
    case 4:
        return kMissile;
    default:
        return kLaser;
    }
}

int ShipConfigState::PartClass(int part)
{
    return Ship()[Part(part) + 1] & 7;
}

int ShipConfigState::Price(int part, int classNumber) const
{
    const uint8_t* table = g_starflightData.OverlayData(kOverlay, kPrices, 50);
    const int index = (part - 1) * 5 + (5 - classNumber);
    return table ? ReadWord(table + index * 2) : 0;
}

std::string ShipConfigState::HelpText() const
{
    switch (m_Mode)
    {
    case Mode::Menu:
        return "Left/Right: choose   Space: select   Esc: game menu";
    case Mode::Parts:
        return "Up/Down: part   Space: choose   Left/Right: quit";
    case Mode::Class:
        return "Up/Down: class   Space: buy   Left/Right: quit";
    default:
        return "";
    }
}

void ShipConfigState::OnEnter()
{
    if (!g_gameInProgress)
    {
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }
    m_Ready = LoadStarflightArt(m_Status) && !GraphicsText(kShip).empty() && !Text(kClass).empty() && Ship();
    if (!m_Ready && m_Status.empty())
        m_Status = "Ship configuration (CONFIG-OV) is not in this STARA.COM";
    while (GetKeyPressed() != 0)
    {
    }
    ClearSteps();
    if (!m_Ready)
        return;

    // (U-CONFIG).
    Bank::InitBalance();
    m_Mode = Mode::Menu;
    m_Cursor = 0;
    DrawScreen();
    DrawCursorBox(g_starflightData.OverlayData(kOverlay, kBarCursors, 21), m_Cursor, Ega(Colors::kDarkGreen));
}

// ---------------------------------------------------------------------------
// Drawing (SHIPGRPH-OV)

void ShipConfigState::DrawScreen()
{
    m_Screen.Clear(Ega(Colors::kBlack));

    // WF21D: the frame and title.
    const int frame = Ega(Colors::kDarkBlue);
    const int lines[][4] = {
        { 0x9D, 1, 2, 1 },          { 0x9D, 0x0B, 2, 0x0B },   { 0x9D, 0x1A, 2, 0x1A },   { 0x9D, 0xB6, 2, 0xB6 },
        { 2, 0xC6, 0x9D, 0xC6 },    { 1, 0xC6, 1, 1 },         { 0x9E, 0xC6, 0x9E, 1 },   { 0x50, 0xB5, 0x50, 0x1B },
        { 0x15, 2, 0x15, 0x0A },    { 0x3B, 2, 0x3B, 0x0A },   { 0x63, 2, 0x63, 0x0A },   { 0x7F, 2, 0x7F, 0x0A },
    };
    for (const auto& line : lines)
        m_Screen.Line(line[0], line[1], line[2], line[3], frame);
    SmallLogo(0x15, 0xC3, frame, false);
    const int x = m_Screen.Text(Font(3), 0x27, 0xC2, GraphicsText(kShip), Ega(Colors::kBlue)) + 6;
    m_Screen.Text(Font(3), x, 0xC2, GraphicsText(kConfiguration), Ega(Colors::kBlue));

    // WF310 and WF40F: the labels.
    const int white = Ega(Colors::kWhite);
    const Starflight::Font& small = Font(1);
    const int labels[][3] = {
        { kPodsLabel, kPodsValue, 0xAE },       { kEnginesLabel, kEnginesValue, 0x9F },
        { kShieldingLabel, kShieldsValue, 0x95 }, { kArmorLabel, kArmorValue, 0x8B },
        { kMissileLabel, kMissilesValue, 0x81 }, { kLaserLabel, kLasersValue, 0x77 },
    };
    for (const auto& label : labels)
    {
        m_Screen.Text(small, 7, label[2], GraphicsText(label[0]), white);
        m_Screen.Text(small, 0x56, label[2], GraphicsText(label[1]), white);
    }
    for (int i = 0; i < 5; ++i)
    {
        int after = m_Screen.Text(small, 0x0F, i * 10 + 0x36, GraphicsText(kClassLabel), white);
        after = m_Screen.Text(small, after, i * 10 + 0x36, std::to_string(5 - i), white);
        m_Screen.Text(small, after, i * 10 + 0x36, GraphicsText(kDots), white);
    }
    m_Screen.Text(small, 6, 8, GraphicsText(kBuy), white);
    m_Screen.Text(small, 0x20, 8, GraphicsText(kSell), white);
    m_Screen.Text(small, 0x44, 8, GraphicsText(kRepairItem), white);
    m_Screen.Text(small, 0x6A, 8, GraphicsText(kNameItem), white);
    m_Screen.Text(small, 0x87, 8, GraphicsText(kExit), white);
    m_Screen.Text(small, 0x56, 0x36, GraphicsText(kMass), white);
    m_Screen.Text(small, 0x56, 0x2C, GraphicsText(kAcceleration), white);
    m_Screen.Text(small, 0x56, 0x22, GraphicsText(kEndurium), white);
    ShowMassAndAcceleration();
    ShowEndurium();
    BalanceMessage();
    DrawShip();
    ShowClasses();
}

void ShipConfigState::DrawShip()
{
    // (.SHIP): the hull, the shield's red outline, the laser, the missiles
    // and the pods.
    uint8_t* ship = Ship();
    const int blue = Ega(Colors::kDarkBlue);
    auto bitmap = [&](int address, int width, int height, int x, int y, int color)
    {
        if (const uint8_t* bits = g_starflightData.OverlayData(kGraphics, address, (width * height + 15) / 16 * 2))
            m_Screen.Bitmap(bits, width, height, x, y, color);
    };
    bitmap(kPictureUpper, 0x20, 0x11, 0x55, 0x6A, blue);
    bitmap(kPictureLower, 0x20, 0x11, 0x55, 0x4F, blue);
    bitmap(kPictureMiddle, 0x28, 0x0A, 0x65, 0x59, blue);
    bitmap(kPictureNose, 0x0C, 0x16, 0x8D, 0x5F, blue);

    const int outline = (ship[kShield + 1] & 7) ? Ega(Colors::kRed) : Ega(Colors::kBlack);
    const int points[][2] = { { 0x53, 0x3C }, { 0x53, 0x6D }, { 0x69, 0x6D }, { 0x86, 0x63 },
                              { 0x96, 0x63 }, { 0x9B, 0x5E }, { 0x9B, 0x4B }, { 0x96, 0x46 },
                              { 0x84, 0x46 }, { 0x68, 0x3C }, { 0x53, 0x3C } };
    for (int i = 0; i + 1 < 11; ++i)
        m_Screen.Line(points[i][0], points[i][1], points[i + 1][0], points[i + 1][1], outline);

    bitmap(kLaserBitmap, 8, 8, 0x6B, 0x58, (ship[kLaser + 1] & 7) ? Ega(Colors::kLightBlue) : blue);
    const int missiles = (ship[kMissile + 1] & 7) ? Ega(Colors::kLightBlue) : Ega(Colors::kBlack);
    bitmap(kMissileUpper, 9, 3, 0x60, 0x6B, missiles);
    bitmap(kMissileLower, 9, 3, 0x60, 0x40, missiles);
    DrawPods();
}

void ShipConfigState::DrawPods()
{
    // (.PODS): sixteen 2 x 2 squares, grey where a pod is fitted.
    const int pods = ReadWord(Ship() + kPods);
    const uint8_t* square = g_starflightData.OverlayData(kGraphics, kPodBitmap, 2);
    int mask = 1;
    for (int i = 0; i < 8; ++i)
    {
        const int x = i * 3 + 0x76;
        const int rows[2] = { 0x50 + (i > 1 ? 1 : 0), 0x59 + (i < 2 ? 1 : 0) };
        for (int row : rows)
        {
            if (square)
                m_Screen.Bitmap(square, 2, 2, x, row, (pods & mask) ? Ega(Colors::kGrey1) : Ega(Colors::kBlack));
            mask <<= 1;
        }
    }
}

void ShipConfigState::ShowClasses()
{
    // WEADD: each part's class, then the pods' count, mass and acceleration.
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    for (int part = 1; part <= 5; ++part)
    {
        const int y = (5 - part) * 10 + 0x77;
        m_Screen.Fill(0x7D, y - 4, 0x7D + 7 * 4, y, black);
        const int classNumber = PartClass(part);
        if (classNumber)
        {
            const int after = m_Screen.Text(Font(1), 0x7D, y, Text(kClass), white);
            m_Screen.Text(Font(1), after, y, std::to_string(classNumber) + " ", white);
        }
        else
        {
            m_Screen.Text(Font(1), 0x7D, y, Text(kNone), white);
        }
    }
    m_Screen.Fill(0x85, 0xAE - 4, 0x85 + 8, 0xAE, black);
    m_Screen.Text(Font(1), 0x85, 0xAE, RightAligned(Bits(ReadWord(Ship() + kPods)), 2), white);
    ShowMassAndAcceleration();
}

void ShipConfigState::ShowMassAndAcceleration()
{
    // (.MASS) and (.ACC).
    uint8_t* ship = Ship();
    int mass = 0x32 + (ReadWord(ship + kEngine) != 0 ? 0x32 : 0);
    const int armorClass = ship[kArmor + 1] & 7;
    mass += armorClass * armorClass * 9;
    mass += Bits(ReadWord(ship + kPods)) * 10;
    mass += 5 * (((ship[kLaser + 1] & 7) > 0) + ((ship[kMissile + 1] & 7) > 0) + ((ship[kShield + 1] & 7) > 0));
    WriteWord(ship + kMassAt, mass);
    const int acceleration = mass ? (ship[kEngine + 1] & 7) * 500 / mass : 0;
    WriteWord(ship + kAccelerationAt, acceleration);
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    m_Screen.Fill(0x69, 0x36 - 4, 0x69 + 16, 0x36, black);
    m_Screen.Text(Font(1), 0x69, 0x36, RightAligned(mass, 4), white);
    m_Screen.Fill(0x8B, 0x2C - 4, 0x8B + 8, 0x2C, black);
    m_Screen.Text(Font(1), 0x8B, 0x2C, RightAligned(acceleration, 2), white);
}

void ShipConfigState::ShowEndurium()
{
    // WEF1A: the Endurium in the hold, in cubic meters (the 3 raised).
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    m_Screen.Fill(0x7E, 0x22 - 4, 0x7E + 24, 0x22, black);
    int amount = 0;
    const int hold = FindChild(FindInstanceOfClass("SHIP"), "BOX", 0x17);
    const int elements = hold ? FindChild(hold, "BOX", 0x0A) : 0;
    const int endurium = elements ? FindChild(elements, "ELEMENT", 6) : 0;
    if (const uint8_t* bytes = endurium ? g_world.data.MutableInstanceBytes(endurium) : nullptr)
        amount = ReadWord(bytes + 0x0B);
    int x = m_Screen.Text(Font(1), 0x7E, 0x22, RightAligned(amount / 10, 3), white);
    x = m_Screen.Text(Font(1), x, 0x22, GraphicsText(kPoint), white);
    x = m_Screen.Text(Font(1), x, 0x22, std::to_string(amount % 10), white);
    x = m_Screen.Text(Font(1), x, 0x22, GraphicsText(kMeters), white);
    m_Screen.Text(Font(1), x, 0x25, "3", white);
}

void ShipConfigState::BalanceMessage()
{
    // (BALANCEMESS).
    ClearMessageLine(0, Ega(Colors::kBlack));
    const int white = Ega(Colors::kWhite);
    int x = m_Screen.Text(Font(1), 5, 0x17, GraphicsText(kYourBalance), white);
    x = m_Screen.Text(Font(1), x, 0x17, std::to_string(Bank::Balance()) + " ", white);
    m_Screen.Text(Font(1), x, 0x17, GraphicsText(kBalanceMu), white);
}

void ShipConfigState::QuitMessage()
{
    // (QUIT.
    ClearMessageLine(1, Ega(Colors::kBlack));
    m_Screen.Text(Font(1), 0x3F, 0x11, OverlayText("MISC-OV", kQuit), Ega(Colors::kWhite));
}

void ShipConfigState::PauseThenQuitMessage()
{
    const Mode resume = m_Mode;
    m_Mode = Mode::Script;
    QueueMessagePause(kPause);
    Queue([this, resume]()
          {
              QuitMessage();
              m_Mode = resume;
              return true;
          });
}

void ShipConfigState::InsufficientFunds()
{
    // (0$$$.
    ClearMessageLine(1, Ega(Colors::kBlack));
    MessageLine(1, 0x12, OverlayText("MISC-OV", kInsufficient), Ega(Colors::kWhite));
    PauseThenQuitMessage();
}

// ---------------------------------------------------------------------------
// BUY and SELL (WF14C)

void ShipConfigState::StartParts(bool buying)
{
    m_Buying = buying;
    QuitMessage();
    const int blue = Ega(Colors::kBlue);
    m_Screen.Line(2, 0xB5, 0x4F, 0xB5, blue);
    m_Screen.Line(2, 0x1B, 0x4F, 0x1B, blue);
    m_Screen.Line(2, 0xB5, 2, 0x1B, blue);
    m_Screen.Line(0x4F, 0xB5, 0x4F, 0x1B, blue);
    m_PartCursor = 0;
    DrawCursorBox(g_starflightData.OverlayData(kOverlay, kPartCursors, 25), m_PartCursor, Ega(Colors::kDarkGreen));
    ShowPrices();
    m_Mode = Mode::Parts;
}

void ShipConfigState::ShowPrices()
{
    // WEBB5, then WEBE9 (buying) or WED20 (selling).
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    const Starflight::Font& small = Font(1);
    for (int i = 0; i < 5; ++i)
        m_Screen.Fill(0x36, 0x36 + i * 10 - 4, 0x36 + 24, 0x36 + i * 10, black);
    m_Screen.Fill(0x37, 0xAE - 4, 0x37 + 16, 0xAE, black);
    m_SellValue = 0;
    const int part = m_PartCursor;
    if (m_Buying)
    {
        if (part == 0)
        {
            m_Screen.Text(small, 0x3B, 0xAE, std::to_string(kPodPrice) + " ", white);
            return;
        }
        for (int k = 0; k < 5; ++k)
            m_Screen.Text(small, 0x37, 0x36 + k * 10, RightAligned(static_cast<int64_t>(Price(part, 5 - k)) * 100, 6), white);
        return;
    }
    if (part == 0)
    {
        const int pods = Bits(ReadWord(Ship() + kPods));
        if (pods)
            m_Screen.Text(small, 0x37, 0xAE, RightAligned(pods * kPodPrice, 4), white);
        return;
    }
    // WECB0: what the part fetches, by its condition, beside its class.
    const int classNumber = PartClass(part);
    if (classNumber == 0)
        return;
    const int condition = Ship()[Part(part)] & 0x7F;
    m_SellValue = std::max<int64_t>(static_cast<int64_t>(Price(part, classNumber)) * condition / 105 * 100, 5);
    m_Screen.Text(small, 0x37, (5 - classNumber) * 10 + 0x36, RightAligned(m_SellValue, 6), white);
}

void ShipConfigState::EndParts()
{
    const int black = Ega(Colors::kBlack);
    for (int i = 0; i < 5; ++i)
        m_Screen.Fill(0x36, 0x36 + i * 10 - 4, 0x36 + 24, 0x36 + i * 10, black);
    m_Screen.Fill(0x37, 0xAE - 4, 0x37 + 16, 0xAE, black);
    m_Screen.Line(2, 0xB5, 0x4F, 0xB5, black);
    m_Screen.Line(2, 0x1B, 0x4F, 0x1B, black);
    m_Screen.Line(2, 0xB5, 2, 0x1B, black);
    m_Screen.Line(0x4F, 0xB5, 0x4F, 0x1B, black);
    DrawCursorBox(g_starflightData.OverlayData(kOverlay, kPartCursors, 25), m_PartCursor, Ega(Colors::kDarkGreen));
    ClearMessageLine(1, black);
    m_Mode = Mode::Menu;
}

void ShipConfigState::Buy()
{
    // WEFCC.
    if (m_PartCursor == 0)
    {
        BuyPods();
        return;
    }
    if (PartClass(m_PartCursor) != 0)
    {
        ClearMessageLine(1, Ega(Colors::kBlack));
        MessageLine(1, 0x0E, Text(kDeEquipFirst), Ega(Colors::kWhite));
        PauseThenQuitMessage();
        return;
    }
    // WEF52: the green box on the class rows, class 1 first.
    m_ClassCursor = 0;
    m_Screen.XorBlock(0x0E, 0x60, 0x1D, 9, Ega(Colors::kDarkGreen));
    m_Mode = Mode::Class;
}

void ShipConfigState::BuyPods()
{
    // WED6A.
    uint8_t* ship = Ship();
    const int pods = ReadWord(ship + kPods);
    if (Bits(pods) < kMaxPods && Bank::CanAfford(kPodPrice))
    {
        Bank::Add(-kPodPrice);
        BalanceMessage();
        for (int bit = 0; bit < kMaxPods; ++bit)
        {
            if ((pods & (1 << bit)) == 0)
            {
                WriteWord(ship + kPods, pods | (1 << bit));
                WriteWord(ship + kFreeCargo, ReadWord(ship + kFreeCargo) + kPodVolume);
                break;
            }
        }
        DrawPods();
        ShowClasses();
        return;
    }
    ClearMessageLine(1, Ega(Colors::kBlack));
    if (Bits(pods) == kMaxPods)
    {
        MessageLine(1, 0x1B, Text(kNoPodBays), Ega(Colors::kWhite));
        PauseThenQuitMessage();
    }
    else
    {
        InsufficientFunds();
    }
}

void ShipConfigState::BuyClass()
{
    // WEE20: pay, fit the part new (condition 100), and for shields and
    // armor set their points.
    const int part = m_PartCursor;
    const int classNumber = m_ClassCursor + 1;
    const int64_t cost = static_cast<int64_t>(Price(part, classNumber)) * 100;
    if (!Bank::CanAfford(cost))
    {
        InsufficientFunds();
        return;
    }
    Bank::Add(-cost);
    uint8_t* ship = Ship();
    ship[Part(part)] = 100;
    ship[Part(part) + 1] = static_cast<uint8_t>(classNumber);
    const int points = classNumber * 500;
    if (part == 2)
    {
        WriteWord(ship + kShieldPoints, points);
    }
    else if (part == 3)
    {
        const int old = static_cast<int16_t>(ReadWord(ship + kArmorPoints));
        if (old < 250)
        {
            const int black = Ega(Colors::kBlack);
            const int white = Ega(Colors::kWhite);
            ClearMessageLine(0, black);
            ClearMessageLine(1, black);
            MessageLine(0, 0x25, Text(kArmorWarning1), white);
            MessageLine(1, 0x21, Text(kArmorWarning2), white);
            m_Mode = Mode::Script;
            QueueMessagePause(kPause * 2);
            Queue([this, black]()
                  {
                      ClearMessageLine(0, black);
                      ClearMessageLine(1, black);
                      BalanceMessage();
                      QuitMessage();
                      return true;
                  });
        }
        const int value = points / 2 + old;
        // The armor's class follows its points.
        ship[kArmor + 1] = static_cast<uint8_t>(value * classNumber / ((classNumber + 1) * 250));
        WriteWord(ship + kArmorPoints, value);
    }
    // Leave the class rows.
    m_Screen.XorBlock(0x0E, 0x60 - m_ClassCursor * 10, 0x1D, 9, Ega(Colors::kDarkGreen));
    DrawShip();
    ShowClasses();
    if (!Busy())
        BalanceMessage();
    ShowPrices();
    if (m_Mode == Mode::Script)
    {
        Queue([this]()
              {
                  m_Mode = Mode::Parts;
                  return true;
              });
    }
    else
    {
        m_Mode = Mode::Parts;
    }
}

void ShipConfigState::Sell()
{
    // WF0DA.
    uint8_t* ship = Ship();
    const int part = m_PartCursor;
    if (part != 0)
    {
        if (m_SellValue == 0)
            return;
        // The part goes; armor keeps its condition byte and at most 250 points.
        const int field = Part(part);
        const int keep = field == kArmor ? ship[field] : 0;
        WriteWord(ship + field, keep);
        if (part == 2)
            WriteWord(ship + kShieldPoints, 0);
        else if (part == 3)
            WriteWord(ship + kArmorPoints, std::min<int>(250, static_cast<int16_t>(ReadWord(ship + kArmorPoints))));
        Bank::Add(m_SellValue);
        DrawShip();
        ShowClasses();
        BalanceMessage();
        ShowPrices();
        return;
    }
    // WF041: the last pod, if it is empty.
    const int pods = ReadWord(ship + kPods);
    if (static_cast<int16_t>(ReadWord(ship + kFreeCargo)) > 499 && pods)
    {
        for (int bit = kMaxPods - 1; bit >= 0; --bit)
        {
            if (pods & (1 << bit))
            {
                WriteWord(ship + kPods, pods & ~(1 << bit));
                Bank::Add(kPodPrice);
                WriteWord(ship + kFreeCargo, ReadWord(ship + kFreeCargo) - kPodVolume);
                break;
            }
        }
        DrawPods();
        ShowClasses();
        BalanceMessage();
    }
    else if (pods)
    {
        ClearMessageLine(1, Ega(Colors::kBlack));
        MessageLine(1, 0x10, Text(kPodNotEmpty), Ega(Colors::kWhite));
        PauseThenQuitMessage();
    }
    ShowPrices();
}

// ---------------------------------------------------------------------------
// REPAIR (WF346) and NAME (WF3FD)

void ShipConfigState::Repair()
{
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    ClearMessageLine(0, black);
    ClearMessageLine(1, black);
    uint8_t* ship = Ship();

    // WF226: each part's price for its damage (a little over), but armor by
    // its own rule, the sensors and communications, and the lost armor points.
    int64_t cost = 0;
    auto partCost = [&](int part) -> int64_t
    {
        const int classNumber = PartClass(part);
        if (!classNumber)
            return 0;
        const int condition = ship[Part(part)] & 0x7F;
        return static_cast<int64_t>(Price(part, classNumber)) * ((100 - condition) * 105 / 100);
    };
    for (int part = 1; part < 6; ++part)
        cost += partCost(part);
    cost -= partCost(3);
    cost += static_cast<int64_t>(100 - (ship[kArmor] & 0x7F)) * 250;
    cost += static_cast<int64_t>(200 - ((ship[kSensors] & 0x7F) + (ship[kCommunications] & 0x7F))) * 100;
    cost += static_cast<int64_t>(std::max(0, ((ship[kArmor + 1] & 7) + 1) * 250 -
                                                  static_cast<int16_t>(ReadWord(ship + kArmorPoints)))) *
            4;

    m_Mode = Mode::Script;
    auto finish = [this, black]()
    {
        ClearMessageLine(1, black);
        BalanceMessage();
        m_Mode = Mode::Menu;
    };
    if (cost == 0)
    {
        MessageLine(0, 0x15, Text(kNoRepairs), white);
        QueueMessagePause(kPause);
        Queue([finish]()
              {
                  finish();
                  return true;
              });
        return;
    }
    // WF288: the cost.
    int x = m_Screen.Text(Font(1), 0x50 - 0x26 * 2, 0x17, Text(kRepairCost), white);
    x = m_Screen.Text(Font(1), x, 0x17, std::to_string(cost) + " ", white);
    m_Screen.Text(Font(1), x, 0x17, Text(kMu), white);
    if (!Bank::CanAfford(cost))
    {
        MessageLine(1, 0x12, OverlayText("MISC-OV", kInsufficient), white);
        QueueMessagePause(kPause);
        Queue([finish]()
              {
                  finish();
                  return true;
              });
        return;
    }
    MessageLine(1, 0x21, Text(kShallWeRepair), white);
    Queue([this, cost, finish]()
          {
              if (m_Input.dx == 0)
                  return false;
              const bool yes = m_Input.dx > 0;
              m_Input = Input{};
              if (yes)
              {
                  // WF2FA: everything back to 100%.
                  Bank::Add(-cost);
                  uint8_t* repaired = Ship();
                  std::fill(repaired + kRepairState, repaired + kRepairState + 7, 0);
                  SetGameVariable("?REPAIR", 0);
                  for (int field = kArmor; field < kArmor + 0x0E; field += 2)
                  {
                      repaired[field + 1] &= 7;
                      repaired[field] = 100;
                  }
                  WriteWord(repaired + kArmorPoints, ((repaired[kArmor + 1] & 7) + 1) * 250);
              }
              finish();
              return true;
          });
}

void ShipConfigState::Name()
{
    const int black = Ega(Colors::kBlack);
    const int white = Ega(Colors::kWhite);
    ClearMessageLine(0, black);
    ClearMessageLine(1, black);
    uint8_t* ship = Ship();
    auto named = [this, white](int line)
    {
        const uint8_t* current = Ship();
        const int length = std::min<int>(current[kName], 15);
        const int x = 0x50 - (length + 0x13) * 2;
        const int after = m_Screen.Text(Font(1), x, 0x17 - line * 6, Text(kShipIsNamed), white);
        m_Screen.Text(Font(1), after, 0x17 - line * 6,
                      std::string(reinterpret_cast<const char*>(current + kName + 1), static_cast<size_t>(length)), white);
    };
    int x = 0;
    int y = 0;
    if (ship[kName] > 0)
    {
        named(0);
        x = m_Screen.Text(Font(1), 0x50 - 0x26 * 2, 0x11, Text(kType), white);
        x = m_Screen.Text(Font(1), x, 0x11, Text(kNew), white);
        y = 0x11;
    }
    else
    {
        x = m_Screen.Text(Font(1), 0x50 - 0x22 * 2, 0x17, Text(kType), white);
        x = m_Screen.Text(Font(1), x, 0x17, Text(kSpace), white);
        y = 0x17;
    }
    x = m_Screen.Text(Font(1), x, y, Text(kShipNameIss), white);
    m_Mode = Mode::Script;
    QueueTextEntry(x, y, 14, false, white,
                   [this, black, named](const std::string& typed)
                   {
                       uint8_t* renamed = Ship();
                       renamed[kName] = static_cast<uint8_t>(typed.size());
                       std::memcpy(renamed + kName + 1, typed.data(), typed.size());
                       ClearMessageLine(0, black);
                       ClearMessageLine(1, black);
                       named(0);
                       QueueMessagePause(kPause);
                       Queue([this]()
                             {
                                 BalanceMessage();
                                 m_Mode = Mode::Menu;
                                 return true;
                             });
                   });
}

// ---------------------------------------------------------------------------

void ShipConfigState::Update()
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
            const uint8_t* cursors = g_starflightData.OverlayData(kOverlay, kBarCursors, 21);
            if (m_Input.dx != 0)
            {
                const int next = std::clamp(m_Cursor + m_Input.dx, 0, static_cast<int>(cursors[0]));
                if (next != m_Cursor)
                {
                    DrawCursorBox(cursors, m_Cursor, Ega(Colors::kDarkGreen));
                    m_Cursor = next;
                    DrawCursorBox(cursors, m_Cursor, Ega(Colors::kDarkGreen));
                }
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                if (m_Cursor == 0)
                    StartParts(true);
                else if (m_Cursor == 1)
                    StartParts(false);
                else if (m_Cursor == 2)
                    Repair();
                else if (m_Cursor == 3)
                    Name();
                else
                {
                    Bank::Transact(Bank::kShipConfiguration);
                    Leave();
                    return;
                }
            }
            break;
        }
        case Mode::Parts:
        {
            const uint8_t* cursors = g_starflightData.OverlayData(kOverlay, kPartCursors, 25);
            if (m_Input.dx != 0)
            {
                EndParts();
                break;
            }
            if (m_Input.dy != 0)
            {
                const int next = std::clamp(m_PartCursor - m_Input.dy, 0, static_cast<int>(cursors[0]));
                if (next != m_PartCursor)
                {
                    DrawCursorBox(cursors, m_PartCursor, Ega(Colors::kDarkGreen));
                    m_PartCursor = next;
                    DrawCursorBox(cursors, m_PartCursor, Ega(Colors::kDarkGreen));
                    ShowPrices();
                }
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                if (m_Buying)
                    Buy();
                else
                    Sell();
            }
            break;
        }
        case Mode::Class:
            if (m_Input.dx != 0)
            {
                m_Screen.XorBlock(0x0E, 0x60 - m_ClassCursor * 10, 0x1D, 9, Ega(Colors::kDarkGreen));
                m_Mode = Mode::Parts;
                break;
            }
            if (m_Input.dy != 0)
            {
                const int next = m_ClassCursor - m_Input.dy;
                if (next >= 0 && next < 5)
                {
                    m_Screen.XorBlock(0x0E, 0x60 - m_ClassCursor * 10, 0x1D, 9, Ega(Colors::kDarkGreen));
                    m_ClassCursor = next;
                    m_Screen.XorBlock(0x0E, 0x60 - m_ClassCursor * 10, 0x1D, 9, Ega(Colors::kDarkGreen));
                }
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                BuyClass();
            }
            break;
        default:
            break;
        }
    }
    RunSteps();
}
