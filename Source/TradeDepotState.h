#ifndef _TRADEDEPOTSTATE_H_
#define _TRADEDEPOTSTATE_H_

#include "RoomState.h"

#include <cstdint>

// The trade depot: buy elements (Endurium among them) and artifacts, sell
// the ship's cargo at half value, have artifacts analysed. A port of the
// original's TDEPOT-OV ((U-DEPOT)), with the item lists of IT-OV; its words
// come from those overlays, the goods from the TRADE-DEPOT and ship's hold
// boxes in the object tree and the ELEMENT and ARTIFACT records.
class TradeDepotState : public RoomState
{
public:
    void OnEnter() override;
    void Update() override;

protected:
    std::string HelpText() const override;

private:
    enum class Mode
    {
        Menu,
        List,   // a list is up: up and down scroll, space acts, left/right quit
        Script,
    };
    enum class Activity
    {
        Buy,
        Sell,
        Analyze,
    };

    // One line of a list (a SCROLL-TEXT in the original).
    struct Line
    {
        std::string text; // 38 characters
        int item = 0;      // the instance the line stands for
        int container = 0; // the box (or the depot's or hold's box) it is in
    };

    std::string Text(int address) const;
    void DrawScreen();
    void DrawMenuCursor();
    void Choose(int item);
    void StartList(Activity activity);
    void BuildList();
    void AddBox(int box, int depth);
    std::string ItemLine(int item, int depth) const;
    void DrawList();
    void DrawBalance();
    void ListMessages();
    void EndList();
    void Act();
    void BuyElement(const Line& line);
    void BuyArtifact(const Line& line);
    void SellElement(const Line& line);
    void SellOther(const Line& line);
    void Analyze(const Line& line);
    void AskVolume(int maximum, std::function<void(int)> done);
    bool CheckPurchase(int volume, int64_t cost);
    void Refused(int text);
    void ToBox(int item, int container);
    int TakeFromBox(int item, int amount);

    int ShipHold() const;
    int DepotStock() const;
    int FreeCargo() const;
    void SetFreeCargo(int value);
    int ElementValue(int species) const;

    Mode m_Mode = Mode::Menu;
    Activity m_Activity = Activity::Buy;
    int m_Cursor = 0;
    int m_Percent = 100;  // %VAL: the share of the value paid
    bool m_ShowUnanalyzed = true; // ???IT: artifacts not analysed still show a price
    std::vector<Line> m_Lines;
    int m_Top = 0;
};

#endif
