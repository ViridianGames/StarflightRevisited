#include "TradeDepotState.h"

#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "Bank.h"
#include "GameGlobals.h"

#include <algorithm>
#include <cstring>
#include <memory>

namespace
{
    const char* kOverlay = "TDEPOT-OV";

    enum TextId
    {
        kCheckingInventory = 0xE354,
        kTrade = 0xE48E,
        kDepot = 0xE49C,
        kYourBalance = 0xE50D,
        kMu = 0xE52B,
        kWelcome = 0xE549,
        kTo = 0xE555,
        kThe = 0xE55C,
        kTrade2 = 0xE56E,
        kDepot2 = 0xE578,
        kWideSelection = 0xE58C,
        kLowestPrices = 0xE5B6,
        kHowMayWeHelp = 0xE5E5,
        kBuy = 0xE63E,
        kSell = 0xE64C,
        kAnalyze = 0xE65B,
        kExit = 0xE66E,
        kScrollList = 0xE69B,
        kItem = 0xE6CB,
        kVolume = 0xE6DA,
        kPressSpacebarTo = 0xE709,
        kOrQuit = 0xE720,
        kBuyWord = 0xE73D,
        kCost = 0xE753,
        kUnit = 0xE764,
        kFor = 0xE787,
        kSale = 0xE78F,
        kValue = 0xE7A6,
        kUnit2 = 0xE7B8,
        kSellWord = 0xE7DB,
        kCargo = 0xE7F6,
        kAnalysis = 0xE812,
        kAnalyzeWord = 0xE825,
        kNoCargoSpace = 0xEA61,
        kTransfer = 0xEC39,
        kHowManyCubicMeters = 0xEC71,
        kEnterVolume = 0xEC95,
        kPoint = 0xECB6,
        kCloseBracket = 0xECBE,
        kQuit = 0xED64,
        kAnalysisCost = 0xEDEB,
        kAnalyzeThis = 0xEE0A,
        kNoArtifacts = 0xEECB,
        kStarshipOrStarport = 0xEEF1,
        kHoldEmpty = 0xF286,
    };
    constexpr int kMenuCursors = 0xE4B4;

    // MISC-OV's "INSUFFICIENT FUNDS" ((.0$$).
    constexpr int kInsufficientFunds = 0xF210;

    // Classes and boxes.
    constexpr int kClassBox = 0x0B;
    constexpr int kClassElement = 0x1A;
    constexpr int kClassArtifact = 0x1C;
    constexpr int kClassScrollText = 0x35;
    constexpr int kElementsBox = 0x0A;
    constexpr int kArtifactsBox = 0x0F;
    constexpr int kSpecimensBox = 0x0E;
    constexpr int kMessagesBox = 0x11;
    constexpr int kDepotBox = 0x16;
    constexpr int kHoldBox = 0x17;
    constexpr int kEndurium = 6;

    // Instance fields.
    constexpr int kQuantity = 0x0B; // INST-QTY (tenths of a cubic meter for elements)
    constexpr int kInstX = 0x0D;
    constexpr int kInstValue = 0x11;
    // SHIP: free cargo space, tenths of a cubic meter.
    constexpr int kFreeCargo = 0x43;
    // Records.
    constexpr int kElementValue = 0x10;
    constexpr int kArtifactText = 0x18;
    constexpr int kArtifactVolume = 0x19;
    constexpr int kArtifactValue = 0x1B;
    constexpr int kArtifactAnalyzed = 0x1D;

    // The list window (WINDOW 0x96 4 16 38).
    constexpr int kListTop = 0x96;
    constexpr int kListLeft = 4;
    constexpr int kListLines = 16;
    constexpr int kAnalysisCostMu = 500;
    constexpr double kPause = 3.5; // WE606
}

std::string TradeDepotState::Text(int address) const
{
    return OverlayText(kOverlay, address);
}

std::string TradeDepotState::HelpText() const
{
    if (m_Mode == Mode::Menu)
        return "Left/Right: choose   Space: select   Esc: game menu";
    if (m_Mode == Mode::List)
        return "Up/Down: scroll   Space: choose   Left/Right: quit";
    return "";
}

int TradeDepotState::ShipHold() const
{
    return FindChild(FindInstanceOfClass("SHIP"), "BOX", kHoldBox);
}

int TradeDepotState::DepotStock() const
{
    return FindChild(FindInstanceOfClass("TRADE-DEPOT"), "BOX", kDepotBox);
}

int TradeDepotState::FreeCargo() const
{
    const uint8_t* ship = g_world.data.MutableInstanceBytes(FindInstanceOfClass("SHIP"));
    return ship ? static_cast<int16_t>(ReadWord(ship + kFreeCargo)) : 0;
}

void TradeDepotState::SetFreeCargo(int value)
{
    if (uint8_t* ship = g_world.data.MutableInstanceBytes(FindInstanceOfClass("SHIP")))
        WriteWord(ship + kFreeCargo, value);
}

int TradeDepotState::ElementValue(int species) const
{
    // Selling, Endurium fetches twice its price (WF0FE).
    const uint8_t* record = g_world.data.RecordBytes(kClassElement, species);
    const int value = record ? ReadWord(record + kElementValue) : 0;
    return (m_Activity == Activity::Sell && species == kEndurium) ? value * 2 : value;
}

void TradeDepotState::OnEnter()
{
    if (!g_gameInProgress)
    {
        g_StateMachine->MakeStateTransition(STATE_MAINMENUSTATE);
        return;
    }
    m_Ready = LoadStarflightArt(m_Status) && !Text(kTrade).empty() && ShipHold() != 0 && DepotStock() != 0;
    if (!m_Ready && m_Status.empty())
        m_Status = "The trade depot (TDEPOT-OV) is not in this STARA.COM";
    while (GetKeyPressed() != 0)
    {
    }
    ClearSteps();
    if (!m_Ready)
        return;
    m_Mode = Mode::Menu;
    m_Cursor = 0;
    m_Lines.clear();
    DrawScreen();
    DrawMenuCursor();
}

void TradeDepotState::DrawScreen()
{
    // WE408: the grey screen and its frame.
    const int grey = Ega(Colors::kGrey2);
    const int blue = Ega(Colors::kBlue);
    const int white = Ega(Colors::kWhite);
    m_Screen.Clear(grey);
    m_Screen.Line(2, 1, 0x9D, 1, blue);
    m_Screen.Line(2, 0x0B, 0x9D, 0x0B, blue);
    m_Screen.Line(2, 0xB9, 0x9D, 0xB9, blue);
    m_Screen.Line(1, 0xB9, 1, 1, blue);
    m_Screen.Line(0x9E, 0xB9, 0x9E, 1, blue);
    m_Screen.Line(0x22, 2, 0x22, 0x0A, blue);
    m_Screen.Line(0x47, 2, 0x47, 0x0A, blue);
    m_Screen.Line(0x78, 2, 0x78, 0x0A, blue);
    int x = m_Screen.Text(Font(3), 0x5C, 0xC4, Text(kTrade), blue) + 6;
    m_Screen.Text(Font(3), x, 0xC4, Text(kDepot), blue);
    SmallLogo(0x4B, 0xC5, blue, false);

    // WE628: the bar.
    const Starflight::Font& small = Font(1);
    m_Screen.Text(small, 0x0C, 8, Text(kBuy), white);
    m_Screen.Text(small, 0x2D, 8, Text(kSell), white);
    m_Screen.Text(small, 0x52, 8, Text(kAnalyze), white);
    m_Screen.Text(small, 0x84, 8, Text(kExit), white);

    // WE537: the welcome.
    x = m_Screen.Text(Font(2), 0x2B, 0xB3, Text(kWelcome), blue) + 4;
    x = m_Screen.Text(Font(2), x, 0xB3, Text(kTo), blue) + 4;
    m_Screen.Text(Font(2), x, 0xB3, Text(kThe), blue);
    x = m_Screen.Text(Font(3), 0x35, 0xA5, Text(kTrade2), blue) + 4;
    m_Screen.Text(Font(3), x, 0xA5, Text(kDepot2), blue);
    m_Screen.Text(small, 0x16, 0x78, Text(kWideSelection), white);
    m_Screen.Text(small, 0x0D, 0x6E, Text(kLowestPrices), white);
    m_Screen.Text(small, 0x1B, 0x64, Text(kHowMayWeHelp), white);
}

void TradeDepotState::DrawMenuCursor()
{
    DrawCursorBox(g_starflightData.OverlayData(kOverlay, kMenuCursors, 17), m_Cursor, Ega(Colors::kBlue));
}

void TradeDepotState::Choose(int item)
{
    if (item == 0)
        StartList(Activity::Buy);
    else if (item == 1)
        StartList(Activity::Sell);
    else if (item == 2)
        StartList(Activity::Analyze);
    else
    {
        Bank::Transact(Bank::kTradeDepot);
        Leave();
    }
}

// ---------------------------------------------------------------------------
// Lists

std::string TradeDepotState::ItemLine(int item, int depth) const
{
    // ITEM>PAD: the name from its indent, dots to column 30, the volume
    // ending at column 32 with one decimal, the price ending at column 38.
    const Starflight::DataArchive& data = g_world.data;
    const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(data.InstanceIndex(item))];
    const uint8_t* bytes = data.InstanceBytes(node);
    std::string text(0x26, ' ');
    const size_t start = static_cast<size_t>(std::min(depth * 2, 0x1C));
    for (size_t i = start; i < 0x1D; ++i)
        text[i] = '.';
    auto name = [&](const uint8_t* source, size_t length)
    {
        for (size_t i = 0; i < length && start + i < text.size(); ++i)
            text[start + i] = static_cast<char>(source[i]);
    };
    auto amounts = [&](int value, int quantity)
    {
        const std::string whole = std::to_string(static_cast<unsigned>(quantity) / 10);
        for (size_t i = 0; i < whole.size(); ++i)
            text[0x1E - whole.size() + i] = whole[i];
        text[0x1E] = '.';
        text[0x1F] = static_cast<char>('0' + static_cast<unsigned>(quantity) % 10);
        const std::string price = std::to_string(static_cast<uint32_t>(static_cast<uint16_t>(value)) * m_Percent / 100);
        for (size_t i = 0; i < price.size() && i <= 0x25; ++i)
            text[0x25 - price.size() + 1 + i] = price[i];
    };
    if (!bytes)
        return text;
    const uint8_t* record = data.RecordBytes(node.classId, node.species);
    switch (node.classId)
    {
    case kClassBox:
        if (record)
            name(record, 16);
        break;
    case kClassElement:
        if (record)
            name(record, 16);
        amounts(ElementValue(node.species) * 10, ReadWord(bytes + kQuantity));
        break;
    case kClassArtifact:
        if (record)
        {
            name(record, 0x18);
            const bool unknown = (record[kArtifactAnalyzed] == 0) && !m_ShowUnanalyzed;
            amounts(unknown ? 0 : ReadWord(record + kArtifactValue), ReadWord(record + kArtifactVolume));
            if (unknown)
                text.replace(0x23, 3, "???");
        }
        break;
    default:
        // Specimens and the like: their own value and amount.
        if (record)
            name(record, 16);
        amounts(ReadWord(bytes + kInstValue), ReadWord(bytes + kQuantity));
        break;
    }
    return text;
}

void TradeDepotState::AddBox(int box, int depth)
{
    // BOX>LIST: the box, then everything in it, depth first.
    Line header;
    header.text = ItemLine(box, depth);
    header.item = box;
    header.container = g_world.data.ParentOffset(box);
    m_Lines.push_back(header);
    const int boxClass = kClassBox;
    for (int child : ChildOffsets(box))
    {
        const Starflight::InstanceNode& node =
            g_world.data.Instances()[static_cast<size_t>(g_world.data.InstanceIndex(child))];
        if (node.classId == kClassScrollText)
            continue;
        if (node.classId == boxClass)
        {
            AddBox(child, depth + 1);
            continue;
        }
        Line line;
        line.text = ItemLine(child, depth + 1);
        line.item = child;
        line.container = box;
        m_Lines.push_back(line);
    }
}

void TradeDepotState::BuildList()
{
    m_Lines.clear();
    const Starflight::DataArchive& data = g_world.data;
    if (m_Activity == Activity::Buy)
    {
        for (int box : ChildOffsets(DepotStock()))
            AddBox(box, 0);
    }
    else if (m_Activity == Activity::Sell)
    {
        for (int box : ChildOffsets(ShipHold()))
        {
            const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(data.InstanceIndex(box))];
            if (node.classId == kClassBox && node.species != kMessagesBox)
                AddBox(box, 0);
        }
    }
    else
    {
        if (const int box = FindChild(ShipHold(), "BOX", kArtifactsBox))
            AddBox(box, 0);
        if (const int box = FindChild(DepotStock(), "BOX", kArtifactsBox))
            AddBox(box, 0);
    }
    m_Top = std::clamp(m_Top, 0, std::max(0, static_cast<int>(m_Lines.size()) - 1));
}

void TradeDepotState::DrawList()
{
    // WE921 and the cursor bar on the top line (WE917).
    const int grey = Ega(Colors::kGrey2);
    m_Screen.Fill(3, kListTop - kListLines * 7 + 2, 0x9C, kListTop + 1, grey);
    for (int i = 0; i < kListLines && m_Top + i < static_cast<int>(m_Lines.size()); ++i)
        m_Screen.Text(Font(1), kListLeft, kListTop - i * 7, m_Lines[static_cast<size_t>(m_Top + i)].text,
                      Ega(Colors::kBlue));
    m_Screen.XorBlock(3, 0x97, 0x9A, 7, Ega(Colors::kBlue));
}

void TradeDepotState::DrawBalance()
{
    // WE4FB: the balance on the line above the messages.
    const int grey = Ega(Colors::kGrey2);
    const int blue = Ega(Colors::kBlue);
    ClearMessageLine(-1, grey);
    const int x = 0x50 - 0x23 * 2;
    int after = m_Screen.Text(Font(1), x, 0x1D, Text(kYourBalance), blue);
    after = m_Screen.Text(Font(1), after, 0x1D, RightAligned(Bank::Balance(), 7), blue);
    m_Screen.Text(Font(1), after, 0x1D, Text(kMu), blue);
}

void TradeDepotState::ListMessages()
{
    const int grey = Ega(Colors::kGrey2);
    const int blue = Ega(Colors::kBlue);
    ClearMessageLine(0, grey);
    ClearMessageLine(1, grey);
    MessageLine(0, 0x1A, Text(kScrollList), blue);
    int length = 0x22;
    int word = kBuyWord;
    if (m_Activity == Activity::Sell)
    {
        length = 0x21;
        word = kSellWord;
    }
    else if (m_Activity == Activity::Analyze)
    {
        length = 0x26;
        word = kAnalyzeWord;
    }
    int x = m_Screen.Text(Font(1), 0x50 - length * 2, 0x11, Text(kPressSpacebarTo), blue);
    x = m_Screen.Text(Font(1), x, 0x11, Text(word), blue);
    m_Screen.Text(Font(1), x, 0x11, Text(kOrQuit), blue);
}

void TradeDepotState::StartList(Activity activity)
{
    m_Activity = activity;
    m_Percent = activity == Activity::Buy ? 100 : 50;
    m_ShowUnanalyzed = activity == Activity::Buy;
    m_Top = 0;

    // WE6BD: the list's frame, headings and messages.
    const int grey = Ega(Colors::kGrey2);
    const int blue = Ega(Colors::kBlue);
    const Starflight::Font& small = Font(1);
    m_Screen.Fill(2, 0x0C, 0x9D, 0xB8, grey);
    m_Screen.Text(small, 4, 0xA0, Text(kItem), blue);
    m_Screen.Text(small, 0x6C, 0xA0, Text(kVolume), blue);
    m_Screen.Line(4, 0x9A, 0x12, 0x9A, blue);
    m_Screen.Line(0x82, 0x9A, 0x6C, 0x9A, blue);
    if (activity == Activity::Buy)
    {
        m_Screen.Text(small, 0x8C, 0xA0, Text(kCost), blue);
        m_Screen.Text(small, 0x8C, 0xA7, Text(kUnit), blue);
        m_Screen.Line(0x8C, 0x9A, 0x9A, 0x9A, blue);
        const int x = m_Screen.Text(Font(2), 0x3E, 0xB3, Text(kFor), blue) + 4;
        m_Screen.Text(Font(2), x, 0xB3, Text(kSale), blue);
    }
    else
    {
        m_Screen.Text(small, 0x88, 0xA0, Text(kValue), blue);
        m_Screen.Text(small, 0x8A, 0xA7, Text(kUnit2), blue);
        m_Screen.Line(0x88, 0x9A, 0x9A, 0x9A, blue);
        if (activity == Activity::Sell)
            m_Screen.Text(Font(2), 0x42, 0xB3, Text(kCargo), blue);
        else
            m_Screen.Text(Font(2), 0x3A, 0xB3, Text(kAnalysis), blue);
    }
    DrawBalance();
    ListMessages();

    // Buying, each element for sale shows how much of it the ship holds (WF054).
    if (activity == Activity::Buy)
    {
        const int stockElements = FindChild(DepotStock(), "BOX", kElementsBox);
        const int holdElements = FindChild(ShipHold(), "BOX", kElementsBox);
        for (int species : { 6, 1, 4, 0x0C, 0x10, 0x14 })
        {
            const int held = holdElements ? FindChild(holdElements, "ELEMENT", species) : 0;
            const uint8_t* heldBytes = held ? g_world.data.MutableInstanceBytes(held) : nullptr;
            const int stocked = stockElements ? FindChild(stockElements, "ELEMENT", species) : 0;
            if (uint8_t* stock = stocked ? g_world.data.MutableInstanceBytes(stocked) : nullptr)
                WriteWord(stock + kQuantity, heldBytes ? ReadWord(heldBytes + kQuantity) : 0);
        }
    }

    BuildList();
    if (m_Lines.empty())
    {
        const int white = Ega(Colors::kWhite);
        m_Mode = Mode::Script;
        if (activity == Activity::Sell)
        {
            m_Screen.Text(small, 0x24, 0x64, Text(kHoldEmpty), white);
        }
        else
        {
            m_Screen.Text(small, 0x1E, 0x68, Text(kNoArtifacts), white);
            m_Screen.Text(small, 0x28, 0x61, Text(kStarshipOrStarport), white);
        }
        QueueMessagePause(kPause);
        Queue([this, grey]()
              {
                  m_Screen.Fill(0x1E, 0x5D, 0x9C, 0x68, grey);
                  EndList();
                  return true;
              });
        return;
    }
    DrawList();
    m_Mode = Mode::List;
}

void TradeDepotState::EndList()
{
    // Back to the bar; the list stays on the screen.
    if (m_Mode == Mode::List && !m_Lines.empty())
        m_Screen.XorBlock(3, 0x97, 0x9A, 7, Ega(Colors::kBlue));
    const int grey = Ega(Colors::kGrey2);
    ClearMessageLine(-1, grey);
    ClearMessageLine(0, grey);
    ClearMessageLine(1, grey);
    m_Lines.clear();
    m_Mode = Mode::Menu;
}

// ---------------------------------------------------------------------------
// Buying and selling

void TradeDepotState::Refused(int text)
{
    // WEA82 / WEA53: a message for a while, then the screen as it was.
    auto saved = std::make_shared<PixelScreen::Pixels>(m_Screen.Save());
    const int grey = Ega(Colors::kGrey2);
    ClearMessageLine(0, grey);
    ClearMessageLine(1, grey);
    if (text == kInsufficientFunds)
        MessageLine(1, 0x12, OverlayText("MISC-OV", kInsufficientFunds), Ega(Colors::kBlue));
    else
        MessageLine(1, 0x18, Text(text), Ega(Colors::kBlue));
    m_Mode = Mode::Script;
    QueueMessagePause(kPause);
    Queue([this, saved]()
          {
              m_Screen.Restore(*saved);
              m_Mode = Mode::List;
              return true;
          });
}

bool TradeDepotState::CheckPurchase(int volume, int64_t cost)
{
    // WEA98.
    if (!Bank::CanAfford(cost))
    {
        Refused(kInsufficientFunds);
        return false;
    }
    if (volume > FreeCargo())
    {
        Refused(kNoCargoSpace);
        return false;
    }
    return true;
}

void TradeDepotState::AskVolume(int maximum, std::function<void(int)> done)
{
    // KEY-ELEM-AMT: how many cubic meters, to a tenth.
    const int grey = Ega(Colors::kGrey2);
    const int blue = Ega(Colors::kBlue);
    ClearMessageLine(0, grey);
    ClearMessageLine(1, grey);
    int x = m_Screen.Text(Font(1), 0x50 - 0x1F * 2, 0x17, Text(kTransfer), blue);
    m_Screen.Text(Font(1), x, 0x17, Text(kHowManyCubicMeters), blue);
    x = m_Screen.Text(Font(1), 0x50 - 0x16 * 2, 0x11, Text(kEnterVolume), blue);
    x = m_Screen.Text(Font(1), x, 0x11, std::to_string(maximum / 10), blue);
    x = m_Screen.Text(Font(1), x, 0x11, Text(kPoint), blue);
    x = m_Screen.Text(Font(1), x, 0x11, std::to_string(maximum % 10), blue);
    x = m_Screen.Text(Font(1), x, 0x11, Text(kCloseBracket), blue);
    m_Mode = Mode::Script;
    QueueTextEntry(x, 0x11, 6, true, blue,
                   [this, maximum, done, grey](const std::string& typed)
                   {
                       // WEACC: whole meters, then at most one decimal.
                       int value = 0;
                       bool whole = true;
                       for (size_t i = 0; i < typed.size(); ++i)
                       {
                           if (typed[i] == '.')
                           {
                               if (i + 1 < typed.size() && typed[i + 1] >= '0' && typed[i + 1] <= '9')
                                   whole = false;
                               continue;
                           }
                           value = value * 10 + (typed[i] - '0');
                           if (!whole)
                               break;
                       }
                       if (whole)
                           value *= 10;
                       value = std::min(std::abs(value), maximum);
                       ClearMessageLine(0, grey);
                       ClearMessageLine(1, grey);
                       m_Mode = Mode::List;
                       done(value);
                   },
                   '.');
}

void TradeDepotState::ToBox(int item, int container)
{
    // >BOX: into the container's box for its kind (made if missing);
    // an element joins any of the same kind already there.
    Starflight::DataArchive& data = g_world.data;
    const uint8_t* itemHeader = data.MutableInstanceBytes(item);
    if (!itemHeader)
        return;
    const int itemClass = itemHeader[9];
    const int species = itemHeader[10];
    int boxSpecies = kSpecimensBox;
    if (itemClass == kClassElement)
        boxSpecies = kElementsBox;
    else if (itemClass == kClassArtifact)
        boxSpecies = kArtifactsBox;
    int box = FindChild(container, "BOX", boxSpecies);
    if (box == 0)
    {
        box = data.CreateInstance(kClassBox, boxSpecies);
        if (box == 0)
            return;
        data.AppendChild(container, box);
    }
    if (itemClass == kClassElement)
    {
        if (const int same = FindChild(box, "ELEMENT", species))
        {
            uint8_t* sameBytes = data.MutableInstanceBytes(same);
            const uint8_t* itemBytes = data.MutableInstanceBytes(item);
            WriteWord(sameBytes + kQuantity, ReadWord(sameBytes + kQuantity) + ReadWord(itemBytes + kQuantity));
            data.DiscardInstance(item);
            return;
        }
    }
    data.InsertFirstChild(box, item);
}

int TradeDepotState::TakeFromBox(int item, int amount)
{
    // BOX>: an element can be split; otherwise the item comes out, and an
    // emptied box goes. Returns the instance taken (detached).
    Starflight::DataArchive& data = g_world.data;
    const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(data.InstanceIndex(item))];
    uint8_t* bytes = data.MutableInstanceBytes(item);
    if (node.classId == kClassElement && ReadWord(bytes + kQuantity) > amount)
    {
        WriteWord(bytes + kQuantity, ReadWord(bytes + kQuantity) - amount);
        const int part = data.CreateInstance(kClassElement, node.species);
        if (part)
            WriteWord(data.MutableInstanceBytes(part) + kQuantity, amount);
        return part;
    }
    const int box = data.ParentOffset(item);
    data.ExtractInstance(item);
    if (box && ChildOffsets(box).empty())
        data.DeleteInstance(box);
    return item;
}

void TradeDepotState::BuyElement(const Line& line)
{
    // WF2F9.
    const Starflight::InstanceNode& node =
        g_world.data.Instances()[static_cast<size_t>(g_world.data.InstanceIndex(line.item))];
    const int species = node.species;
    const int value = std::max(ElementValue(species), 1);
    if (!CheckPurchase(1, value))
        return;
    // WEB74: as much as the hold and the balance allow.
    int maximum = FreeCargo();
    const uint8_t* bytes = g_world.data.MutableInstanceBytes(line.item);
    if (ReadWord(bytes + kInstX) == 0xFFFF && ReadWord(bytes + kInstX + 2) == 0xFFFF)
    {
        maximum = std::min(maximum, ReadWord(bytes + kQuantity));
    }
    else
    {
        int64_t affordable = Bank::Balance() / value;
        if (affordable < 0 || affordable > 0x7FFF)
            affordable = 0x2134;
        maximum = std::max(1, std::min<int>(maximum, static_cast<int>(affordable)));
    }
    const int item = line.item;
    AskVolume(maximum,
              [this, item, species, value](int amount)
              {
                  const int64_t cost = static_cast<int64_t>(amount) * value;
                  if (amount <= 0 || !CheckPurchase(amount, cost))
                  {
                      ListMessages();
                      return;
                  }
                  Bank::Add(-cost);
                  SetFreeCargo(FreeCargo() - amount);
                  uint8_t* stock = g_world.data.MutableInstanceBytes(item);
                  WriteWord(stock + kQuantity, ReadWord(stock + kQuantity) + amount);
                  const int bought = g_world.data.CreateInstance(kClassElement, species);
                  if (bought)
                  {
                      WriteWord(g_world.data.MutableInstanceBytes(bought) + kQuantity, amount);
                      ToBox(bought, ShipHold());
                  }
                  BuildList();
                  DrawList();
                  DrawBalance();
                  ListMessages();
              });
}

void TradeDepotState::BuyArtifact(const Line& line)
{
    // WF2C1.
    const Starflight::InstanceNode& node =
        g_world.data.Instances()[static_cast<size_t>(g_world.data.InstanceIndex(line.item))];
    const uint8_t* record = g_world.data.RecordBytes(kClassArtifact, node.species);
    if (!record)
        return;
    const int volume = ReadWord(record + kArtifactVolume);
    const int value = ReadWord(record + kArtifactValue);
    if (!CheckPurchase(volume, value))
        return;
    Bank::Add(-value);
    SetFreeCargo(FreeCargo() - volume);
    const int item = TakeFromBox(line.item, 0);
    ToBox(item, ShipHold());
    BuildList();
    DrawList();
    DrawBalance();
    ListMessages();
}

void TradeDepotState::SellElement(const Line& line)
{
    // WEFA0: up to all of it, at half value.
    const uint8_t* bytes = g_world.data.MutableInstanceBytes(line.item);
    const int held = ReadWord(bytes + kQuantity);
    const int item = line.item;
    AskVolume(held,
              [this, item](int amount)
              {
                  uint8_t* element = g_world.data.MutableInstanceBytes(item);
                  const int species = g_world.data.Instances()[static_cast<size_t>(g_world.data.InstanceIndex(item))].species;
                  const int sold = std::min(ReadWord(element + kQuantity), amount);
                  if (sold > 0)
                  {
                      const int64_t price = static_cast<int64_t>(ElementValue(species)) * m_Percent / 100 * sold;
                      Bank::Add(price);
                      SetFreeCargo(FreeCargo() + sold);
                      const int taken = TakeFromBox(item, sold);
                      if (taken)
                          g_world.data.DiscardInstance(taken);
                  }
                  BuildList();
                  if (m_Lines.size() < 2)
                  {
                      EndList();
                      return;
                  }
                  DrawList();
                  DrawBalance();
                  ListMessages();
              });
}

void TradeDepotState::SellOther(const Line& line)
{
    // WEF62 (an artifact goes to the depot's stock) and WEF38 (anything
    // else is simply sold).
    Starflight::DataArchive& data = g_world.data;
    const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(data.InstanceIndex(line.item))];
    const uint8_t* bytes = data.InstanceBytes(node);
    if (node.classId == kClassArtifact)
    {
        const uint8_t* record = data.RecordBytes(kClassArtifact, node.species);
        if (!record)
            return;
        Bank::Add(static_cast<int64_t>(ReadWord(record + kArtifactValue)) * m_Percent / 100);
        SetFreeCargo(FreeCargo() + ReadWord(record + kArtifactVolume));
        const int item = TakeFromBox(line.item, 0);
        ToBox(item, DepotStock());
    }
    else
    {
        Bank::Add(static_cast<int64_t>(ReadWord(bytes + kInstValue)) * m_Percent / 100);
        SetFreeCargo(FreeCargo() + ReadWord(bytes + kQuantity));
        data.DiscardInstance(TakeFromBox(line.item, 0));
    }
    BuildList();
    if (m_Lines.size() < 2)
    {
        EndList();
        return;
    }
    DrawList();
    DrawBalance();
    ListMessages();
}

void TradeDepotState::Analyze(const Line& line)
{
    // WEDB9: 500 MU the first time, then the analysis text.
    Starflight::DataArchive& data = g_world.data;
    const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(data.InstanceIndex(line.item))];
    if (node.classId != kClassArtifact)
        return;
    const int species = node.species;
    const uint8_t* record = data.RecordBytes(kClassArtifact, species);
    if (!record)
        return;
    const bool analyzed = record[kArtifactAnalyzed] != 0;

    auto show = [this, species, analyzed]()
    {
        if (!analyzed)
            Bank::Add(-kAnalysisCostMu);
        auto saved = std::make_shared<PixelScreen::Pixels>(m_Screen.Save());
        const int grey = Ega(Colors::kGrey2);
        const int white = Ega(Colors::kWhite);
        m_Screen.Fill(kListLeft, kListTop - kListLines * 7 + 2, 0x9C, kListTop - 7, grey);
        const uint8_t* artifact = g_world.data.RecordBytes(kClassArtifact, species);
        const uint8_t* text = g_world.data.RecordBytes(ClassIdByName("ANALYZE-TEXT"), artifact[kArtifactText]);
        int y = kListTop - 14;
        for (int i = 0; i < 5 && text; ++i)
        {
            std::string row(reinterpret_cast<const char*>(text + i * 0x26), 0x26);
            while (!row.empty() && row.back() == ' ')
                row.pop_back();
            const int indent = (0x26 - static_cast<int>(row.size())) / 2;
            m_Screen.Text(Font(1), kListLeft + indent * 4, y, row, white);
            y -= 7;
        }
        y -= 14;
        m_Screen.Text(Font(1), 0x3F, y, Text(kQuit), white);
        ClearMessageLine(0, grey);
        ClearMessageLine(1, grey);
        m_Mode = Mode::Script;
        Queue([this, saved, species]()
              {
                  if (!m_Input.quit)
                      return false;
                  m_Input = Input{};
                  if (uint8_t* mutableRecord = g_world.data.MutableRecordBytes(kClassArtifact, species))
                      mutableRecord[kArtifactAnalyzed] = 0xFF;
                  m_Screen.Restore(*saved);
                  BuildList();
                  DrawList();
                  DrawBalance();
                  ListMessages();
                  m_Mode = Mode::List;
                  return true;
              });
    };

    if (analyzed)
    {
        show();
        return;
    }
    if (!CheckPurchase(-200, kAnalysisCostMu))
        return;
    const int grey = Ega(Colors::kGrey2);
    const int blue = Ega(Colors::kBlue);
    ClearMessageLine(0, grey);
    ClearMessageLine(1, grey);
    MessageLine(0, 0x12, Text(kAnalysisCost), blue);
    MessageLine(1, 0x1C, Text(kAnalyzeThis), blue);
    m_Mode = Mode::Script;
    Queue([this, show]()
          {
              if (m_Input.dx == 0)
                  return false;
              const bool yes = m_Input.dx > 0;
              m_Input = Input{};
              if (yes)
              {
                  show();
              }
              else
              {
                  ListMessages();
                  m_Mode = Mode::List;
              }
              return true;
          });
}

void TradeDepotState::Act()
{
    if (m_Top < 0 || m_Top >= static_cast<int>(m_Lines.size()))
        return;
    const Line line = m_Lines[static_cast<size_t>(m_Top)];
    const int itemClass =
        g_world.data.Instances()[static_cast<size_t>(g_world.data.InstanceIndex(line.item))].classId;
    switch (m_Activity)
    {
    case Activity::Buy:
        if (itemClass == kClassElement)
            BuyElement(line);
        else if (itemClass == kClassArtifact)
            BuyArtifact(line);
        break;
    case Activity::Sell:
        if (itemClass == kClassElement)
            SellElement(line);
        else if (itemClass != kClassBox)
            SellOther(line);
        break;
    case Activity::Analyze:
        Analyze(line);
        break;
    }
}

// ---------------------------------------------------------------------------

void TradeDepotState::Update()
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
        if (m_Mode == Mode::Menu)
        {
            const uint8_t* cursors = g_starflightData.OverlayData(kOverlay, kMenuCursors, 17);
            if (m_Input.dx != 0)
            {
                const int next = std::clamp(m_Cursor + m_Input.dx, 0, static_cast<int>(cursors[0]));
                if (next != m_Cursor)
                {
                    DrawMenuCursor();
                    m_Cursor = next;
                    DrawMenuCursor();
                }
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                Choose(m_Cursor);
            }
        }
        else if (m_Mode == Mode::List)
        {
            if (m_Input.dy > 0 && m_Top + 1 < static_cast<int>(m_Lines.size()))
            {
                ++m_Top;
                DrawList();
            }
            else if (m_Input.dy < 0 && m_Top > 0)
            {
                --m_Top;
                DrawList();
            }
            if (m_Input.trigger)
            {
                m_Input = Input{};
                Act();
            }
            else if (m_Input.quit)
            {
                m_Input = Input{};
                EndList();
            }
        }
    }
    RunSteps();
}
