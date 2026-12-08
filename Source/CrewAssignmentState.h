#ifndef _CREWASSIGNMENTSTATE_H_
#define _CREWASSIGNMENTSTATE_H_

#include "RoomState.h"

#include <cstdint>

// Crew assignment: one living crew member from the personnel files for each
// of the six posts, captain to doctor, in order. A port of the original's
// ASSCREW-OV ((U-ASSCREW)); the posts are the ASSIGN-CREW instance's six
// pointers, and a crew member at a post carries status bit 8.
class CrewAssignmentState : public RoomState
{
public:
    void OnEnter() override;
    void Update() override;

protected:
    std::string HelpText() const override;

private:
    enum class Mode
    {
        Choosing, // up and down through the files, space assigns
        Done,     // any key leaves
        Script,
    };

    std::string Text(int address) const;
    uint8_t* File();
    uint8_t* Posts();
    void DrawScreen();
    void ShowFile();
    void PageFiles(int dy);
    void Hints(int color);
    void ShowPostName(int post);
    void StartPost(int post);
    void Assign();
    void Finish();

    Mode m_Mode = Mode::Choosing;
    std::vector<int> m_Files;
    int m_File = 0;
    int m_Post = 0;
    int m_Living = 0;
    int m_CursorTop = 0;
    int m_CursorWidth = 0;
};

#endif
