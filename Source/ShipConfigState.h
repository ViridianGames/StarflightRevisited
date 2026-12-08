#ifndef _SHIPCONFIGSTATE_H_
#define _SHIPCONFIGSTATE_H_

#include "RoomState.h"

#include <cstdint>

// Ship configuration: buy and sell cargo pods, engines, shields, armor,
// missile launchers and laser cannons, repair the ship, name it. A port of
// the original's CONFIG-OV ((U-CONFIG)) and its drawing overlay SHIPGRPH-OV;
// the words, price table and the ship's picture come from those overlays,
// the ship from the SHIP instance in the object tree.
class ShipConfigState : public RoomState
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
        Parts,  // BUY or SELL: up and down choose the part, left/right quit
        Class,  // buying a part: up and down choose the class
        Script,
    };

    std::string Text(int address) const;
    std::string GraphicsText(int address) const;
    uint8_t* Ship();
    int Part(int part) const;     // the SHIP field of a part (1 engine ... 5 laser)
    int PartClass(int part);
    int Price(int part, int classNumber) const; // in hundreds of MU

    void DrawScreen();
    void DrawShip();
    void DrawPods();
    void ShowClasses();
    void ShowMassAndAcceleration();
    void ShowEndurium();
    void BalanceMessage();
    void QuitMessage();
    void PauseThenQuitMessage();
    void InsufficientFunds();

    void StartParts(bool buying);
    void ShowPrices();
    void EndParts();
    void Buy();
    void BuyPods();
    void BuyClass();
    void Sell();
    void Repair();
    void Name();

    Mode m_Mode = Mode::Menu;
    bool m_Buying = true;
    int m_Cursor = 0;
    int m_PartCursor = 0;
    int m_ClassCursor = 0;
    int64_t m_SellValue = 0; // WECAA
};

#endif
