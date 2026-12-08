#ifndef _PERSONNELSTATE_H_
#define _PERSONNELSTATE_H_

#include "RoomState.h"

#include <cstdint>

// Personnel: the 25 crew files. Create a crew member (race, then name),
// train a skill for 300 MU a session, delete a file. A port of the
// original's PERSONNEL-OV ((U-PFILE)); its words, tables and layout come
// from that overlay, the races from the CREWMEMBER and PSTATS records, the
// files from the PERSONNEL instance's CREWMEMBER children.
class PersonnelState : public RoomState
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
        Script,
        Race,  // choosing a race: up and down
        Skill, // choosing a skill to train: up and down
        YesNo, // delete? left no, right yes
    };

    std::string Text(int address) const;
    uint8_t* File();
    void DrawScreen();
    void ShowFile();
    void PageFiles(int dy);
    void ShowRace(int race);
    void Choose(int item);
    void Create();
    void Train();
    void Delete();
    void TypeName(bool again);
    void Sessions();
    void BackToMenu();

    Mode m_Mode = Mode::Menu;
    int m_Cursor = 0;
    int m_File = 0;
    std::vector<int> m_Files;
    int m_Race = 0;
    int m_Skill = 0;
    int m_MaxSessions = 0;
};

#endif
