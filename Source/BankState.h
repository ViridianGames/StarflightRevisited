#ifndef _BANKSTATE_H_
#define _BANKSTATE_H_

#include "RoomState.h"

// The bank: the account's last transactions and its balance. A port of the
// original's BANK-OV room ((U-BANK)); its words come from that overlay.
class BankState : public RoomState
{
public:
    void OnEnter() override;
    void Update() override;

protected:
    std::string HelpText() const override { return "Space: leave   Esc: game menu"; }

private:
    void DrawBank();
};

#endif
