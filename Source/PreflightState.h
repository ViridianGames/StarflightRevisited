#ifndef _PREFLIGHTSTATE_H_
#define _PREFLIGHTSTATE_H_

#include "RoomState.h"

// The docking bay's pre-flight check (the original's CHKFLIGHT-OV,
// ?CAN-LEAVE). PreflightProblems() says what keeps the ship in port; when
// anything does, this screen lists where to report, and any key goes back
// to the concourse.
namespace Launch
{
    // Bits: 1 report to Operations, 2 crew assignment, 4 ship
    // configuration, 8 trade depot (fuel). Like the original, it also
    // clears the evaluations already read.
    int PreflightProblems();
    // What the original does as the ship leaves (WEBA2 before flight): the
    // crew members on file but not aboard regain vitality, and the bank
    // pays interest.
    void Takeoff();
    // The problems for PreflightState to show.
    inline int g_problems = 0;
}

class PreflightState : public RoomState
{
public:
    void OnEnter() override;
    void Update() override;

protected:
    std::string HelpText() const override { return "Space: back"; }
};

#endif
