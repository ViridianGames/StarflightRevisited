#ifndef _WARNINGSTATE_H_
#define _WARNINGSTATE_H_

#include "../Geist/Source/State.h"

#include <string>
#include <vector>

// The original's start-up screen: the Interstel police warning against
// unauthorized copies. The original drew it in DOS text mode; this draws the
// same lines, in the same places on an 80 x 25 grid, in SoftSquare. The text
// is read from the player's own data. Any key, or 40 seconds, goes on to the
// main menu.
class WarningState : public State
{
public:
    WarningState() {};
    ~WarningState() override {};

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    std::vector<std::string> m_Lines;
    double m_EnterTime = 0.0;
};

#endif
