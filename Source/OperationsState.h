#ifndef _OPERATIONSSTATE_H_
#define _OPERATIONSSTATE_H_

#include "../Geist/Source/State.h"
#include "GameMenu.h"
#include "PixelScreen.h"

#include <deque>
#include <functional>
#include <string>
#include <vector>

// Interstel Operations, the starport's Orbital Division office: the notices
// Interstel posts as the game goes on, and the evaluations of the planets
// the player recommended for colonies. A port of the original's OP-OV
// overlay; its words and layout come from that overlay in the player's data,
// the notices and evaluations from the game's object tree.
class OperationsState : public State
{
public:
    OperationsState() {};
    ~OperationsState() override {};

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    // The original runs as plain code that waits for keys and time. Here
    // that code is a queue of steps: each step runs every frame until it
    // returns true (most finish at once; a scroll or a wait takes a while).
    // A step may queue more steps to run right after it.
    using Step = std::function<bool()>;
    void Queue(Step step);
    void RunSteps();

    // What the menu is doing between scripts.
    enum class Mode
    {
        Menu,       // the NOTICES / EVALUATION / EXIT bar
        Script,     // steps are running
        Notices,    // reading notices: up and down to move, space to replay
        RepeatAsk,  // "REPEAT LAST NOTICE? [N Y]"
    };

    // One frame's input, as the original's XYSCAN reads it.
    struct Input
    {
        int dx = 0;
        int dy = 0;
        bool trigger = false;
        bool quit = false;
        bool any = false;
    };
    void ReadInput();

    bool LoadText();
    std::string Text(int address) const;
    void DrawRoom();
    void DrawCursor(int item);
    void MoveCursor(int dx);
    void Choose(int item);
    void Leave();

    // Messages in the two lines above the menu bar (CMESS, X0MESS).
    void ClearMessageLine(int line);
    void Message(int line, const std::string& text);

    // The text window: the box the notices and evaluations fill.
    void ClearWindow(const std::string& title, bool withDate, int right);
    void QueueScroll();
    void QueueTyped(const std::string& text, int indent);
    void SetTextCursor(int column, int row);
    void TypeWrapped(const std::string& text);
    void NewLine();

    // Notices.
    struct Notice
    {
        int date = 0;
        std::vector<std::string> paragraphs;
        std::vector<int> byteCounts;
    };
    void ReadNotices();
    bool NoticeAvailable(int index) const;
    void StartNotices();
    void ShowNotice(int index);
    void QueueParagraph(int index, int paragraph);
    void FinishNotice(int index);
    void LeaveNotices();

    // Evaluations.
    void StartEvaluation();
    void QueueSupplemental(int subject, int body, std::function<void()> after);
    void ShowEvaluation(int index);
    std::string DateText(int date) const;

    bool m_Ready = false;
    std::string m_Status;

    PixelScreen m_Screen;
    int m_Background = 0; // the window's colour (WE446)
    int m_Cursor = 0;     // 0 NOTICES, 1 EVALUATION, 2 EXIT
    Mode m_Mode = Mode::Menu;
    Input m_Input;

    std::deque<Step> m_Steps;
    std::vector<Step> m_Then;

    // Where text goes in the window (the original's CTX and CTY), and the
    // pixel column the next word starts at.
    int m_Column = 0;
    int m_Row = 0;
    int m_TextX = 0;

    std::vector<Notice> m_Notices;
    int m_Notice = 0;
    std::vector<int> m_Evaluations; // instance indexes in g_world.data
    int m_BoxCount = 0;             // the evaluation box's INST-QTY

    GameMenu m_Menu;
    std::string m_MenuMessage;
    double m_MenuMessageTime = 0.0;
};

#endif
