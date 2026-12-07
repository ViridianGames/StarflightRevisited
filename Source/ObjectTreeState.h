#ifndef _OBJECTTREESTATE_H_
#define _OBJECTTREESTATE_H_

#include "../Geist/Source/State.h"

#include <string>
#include <vector>

// Browse the original game's INSTANCE object tree: every record, its class,
// links and raw bytes, with its fields and its class record decoded.
class ObjectTreeState : public State
{
public:
    ObjectTreeState() {};
    ~ObjectTreeState() override {};

    void Init(const std::string& configfile) override;
    void Shutdown() override;
    void Update() override;
    void Draw() override;

    void OnEnter() override;
    void OnExit() override;

private:
    struct Row
    {
        int m_Index;       // into Instances()
        bool m_HasChildren;
    };

    void RebuildRows();
    void AddRows(int index);
    void Select(int row);
    void SelectInstance(int index);
    int VisibleRows() const;
    std::vector<std::string> DescribeSelected() const;

    bool m_DataLoaded = false;
    std::string m_Status;

    std::vector<char> m_Expanded; // per instance
    std::vector<Row> m_Rows;      // the visible part of the tree
    int m_Selected = 0;           // row
    int m_Scroll = 0;             // first visible row
    int m_DetailScroll = 0;       // first visible line of the details panel
    float m_TextWidth = 200.0f;   // wrap width for text in the details panel
};

#endif
