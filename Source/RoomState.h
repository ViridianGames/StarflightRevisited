#ifndef _ROOMSTATE_H_
#define _ROOMSTATE_H_

#include "../Geist/Source/State.h"
#include "GameMenu.h"
#include "PixelScreen.h"

#include <deque>
#include <functional>
#include <string>
#include <vector>

// What the starport's rooms share: the original's 160 x 200 screen, its
// keyboard reading (XYSCAN), the game menu on Esc, quick save and load, the
// way back to the concourse, and a queue of steps for the parts of the
// original that wait for time or keys.
class RoomState : public State
{
public:
    void Init(const std::string& configfile) override {}
    void Shutdown() override {}
    void OnExit() override {}
    void Draw() override;

protected:
    // One frame's keys, as XYSCAN reads them: the arrows move; left and
    // right are also the original's "quit" key (Esc and Backspace quit
    // too); any other key is the trigger.
    struct Input
    {
        int dx = 0;
        int dy = 0;
        bool trigger = false;
        bool quit = false;
        bool any = false;
        bool escape = false;
    };
    void ReadInput();

    // Call first in Update(). Runs the game menu while it is open, opens it
    // on Esc when 'menuAllowed', and handles F5/F9. Returns true when the
    // frame is used up (or the state is being left).
    bool HandleGameMenu(bool menuAllowed);
    // Back to the concourse.
    void Leave();

    // The help line under the screen.
    virtual std::string HelpText() const { return ""; }

    // Steps: each runs every frame until it returns true; steps queued
    // while one runs go right after it.
    using Step = std::function<bool()>;
    void Queue(Step step);
    void RunSteps();
    bool Busy() const { return !m_Steps.empty() || !m_Then.empty(); }
    void ClearSteps();
    // Queues a wait for any key.
    void QueueWaitKey();
    void QueueWaitTrigger();
    void QueueDelay(double seconds);
    // Waits up to 'seconds' or for any key (the rooms' message pauses).
    void QueueMessagePause(double seconds);
    // (#IN$: types up to 'maxLength' characters at (x, top) in 'color',
    // drawn in XOR over whatever is there, with the blinking brown '#'
    // cursor. Letters, digits and punctuation (or digits only); a space
    // only after the first character; Backspace deletes; Enter finishes
    // once something is typed. 'done' gets the text.
    void QueueTextEntry(int x, int top, int maxLength, bool digitsOnly, int color,
                        std::function<void(const std::string&)> done, char alsoAllowed = 0);

    // The original's named colours (BLACK 0 ... WHITE 15) to EGA indexes.
    static int Ega(int named);
    static const Starflight::Font& Font(int number);
    // A string printed by an overlay, by its address (a print word, a
    // length byte, the characters).
    static std::string OverlayText(const char* overlay, int address);
    // CMESS: a message centred, by the length the original gives, on one
    // of the two lines above the bottom bar (negative lines are higher).
    void MessageLine(int line, int length, const std::string& text, int color);
    // X0MESS / 0MESS: blanks a message line.
    void ClearMessageLine(int line, int color);
    // BLD-CRS / SET-CRS: the cursor tables the rooms' bars use (last item,
    // then per item: top, x, rows, width), XORed in 'color'.
    void DrawCursorBox(const uint8_t* table, int item, int color);
    // (TRIM: one of the five small corner pieces the rooms' frames use
    // (MISC-OV's table): 0 and 1 3x3 diagonals, 2 a 3x3 plus, 3 and 4 2x2
    // diagonals; its top-left at (x, y).
    void Trim(int x, int y, int type, int color, bool xorMode);
    // .1LOGO: the 10 x 10 Interstel logo, its top-left at (x, y).
    void SmallLogo(int x, int y, int color, bool xorMode);
    // Numbers as the original prints them: D.R right-aligned in 'width'.
    static std::string RightAligned(int64_t value, int width);

    bool m_Ready = false;
    std::string m_Status;
    PixelScreen m_Screen;
    Input m_Input;
    std::string m_Notice;
    double m_NoticeTime = 0.0;

private:
    GameMenu m_Menu;
    std::deque<Step> m_Steps;
    std::vector<Step> m_Then;
};

// Named colours.
namespace Colors
{
    constexpr int kBlack = 0x00;
    constexpr int kDarkBlue = 0x01;
    constexpr int kDarkGreen = 0x02;
    constexpr int kGreen = 0x03;
    constexpr int kRed = 0x04;
    constexpr int kViolet = 0x05;
    constexpr int kBrown = 0x06;
    constexpr int kGrey1 = 0x07;
    constexpr int kGrey2 = 0x08;
    constexpr int kBlue = 0x09;
    constexpr int kLightGreen = 0x0A;
    constexpr int kLightBlue = 0x0B;
    constexpr int kPink = 0x0C;
    constexpr int kOrange = 0x0D;
    constexpr int kYellow = 0x0E;
    constexpr int kWhite = 0x0F;
}

#endif
