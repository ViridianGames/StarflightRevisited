#include "ObjectTreeState.h"

#include "../Geist/Source/Engine.h"
#include "../Geist/Source/Globals.h"
#include "../Geist/Source/StateMachine.h"
#include "GameGlobals.h"
#include "StarflightFields.h"

#include <algorithm>
#include <cstdio>

namespace
{
    constexpr float kListX = 8.0f;
    constexpr float kListY = 24.0f;
    constexpr float kListWidth = 200.0f;
    constexpr float kFooterHeight = 16.0f;
    constexpr float kIndent = 6.0f;
    constexpr int kHexBytesPerLine = 8;

    const Color kPanelFill{ 12, 16, 32, 230 };
    const Color kPanelBorder{ 60, 80, 120, 255 };
    const Color kHighlight{ 40, 70, 120, 255 };
    const Color kText{ 180, 190, 200, 255 };
    const Color kTitle{ 180, 220, 255, 255 };

    float LineHeight()
    {
        return g_smallFontDrawSize + 2.0f;
    }

    void DrawPanel(float x, float y, float w, float h)
    {
        DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), kPanelFill);
        DrawRectangleLines(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), kPanelBorder);
    }

    // Split text into lines no wider than maxWidth in the small font.
    std::vector<std::string> WrapText(const std::string& text, float maxWidth)
    {
        std::vector<std::string> lines;
        std::string line;
        size_t at = 0;
        while (at < text.size())
        {
            size_t end = text.find(' ', at);
            if (end == std::string::npos)
                end = text.size();
            const std::string word = text.substr(at, end - at);
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && MeasureTextEx(*g_smallFont, candidate.c_str(), g_smallFontDrawSize, 1).x > maxWidth)
            {
                lines.push_back(line);
                line = word;
            }
            else
            {
                line = candidate;
            }
            at = end + 1;
        }
        if (!line.empty())
            lines.push_back(line);
        return lines;
    }

    std::string Format(const char* format, int a, int b = 0, int c = 0, int d = 0)
    {
        char buf[128];
        std::snprintf(buf, sizeof(buf), format, a, b, c, d);
        return buf;
    }

    // One line per field: offset, name and value, then its meaning, wrapped.
    void AddFieldLines(std::vector<std::string>& lines, const std::vector<Starflight::FieldDef>& fields,
                       const uint8_t* bytes, float width)
    {
        for (const Starflight::FieldDef& field : fields)
        {
            std::string text = Format("%02X ", field.offset);
            text += field.name[0] ? field.name : Format("(%d bytes)", field.size).c_str();
            text += ": " + Starflight::FormatField(g_starflightData, field, bytes + field.offset);
            if (field.meaning[0])
                text += std::string("  - ") + field.meaning;
            const std::vector<std::string> wrapped = WrapText(text, width);
            for (size_t i = 0; i < wrapped.size(); ++i)
                lines.push_back(i == 0 ? wrapped[i] : "      " + wrapped[i]);
        }
    }
}

void ObjectTreeState::Init(const std::string& /*configfile*/)
{
}

void ObjectTreeState::Shutdown()
{
}

void ObjectTreeState::OnEnter()
{
    m_DataLoaded = LoadStarflightData(m_Status);
    if (!m_DataLoaded)
        return;

    const auto& nodes = g_starflightData.Instances();
    if (m_Expanded.size() != nodes.size())
    {
        // Start with the top two levels open.
        m_Expanded.assign(nodes.size(), 0);
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            if (nodes[i].depth < 2)
                m_Expanded[i] = 1;
        }
        m_Selected = 0;
        m_Scroll = 0;
    }
    RebuildRows();
}

void ObjectTreeState::OnExit()
{
}

void ObjectTreeState::AddRows(int index)
{
    const std::vector<int> children = g_starflightData.Children(index);
    m_Rows.push_back(Row{ index, !children.empty() });
    if (m_Expanded[static_cast<size_t>(index)])
    {
        for (int child : children)
            AddRows(child);
    }
}

void ObjectTreeState::RebuildRows()
{
    m_Rows.clear();
    const auto& nodes = g_starflightData.Instances();
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        if (nodes[i].parent < 0)
            AddRows(static_cast<int>(i));
    }
    Select(m_Selected);
}

int ObjectTreeState::VisibleRows() const
{
    const float height = static_cast<float>(g_Engine->m_RenderHeight) - kListY - kFooterHeight - 4.0f;
    return std::max(1, static_cast<int>(height / LineHeight()));
}

void ObjectTreeState::Select(int row)
{
    if (m_Rows.empty())
        return;
    const int previous = m_Selected;
    m_Selected = std::clamp(row, 0, static_cast<int>(m_Rows.size()) - 1);
    if (m_Selected != previous)
        m_DetailScroll = 0;

    const int visible = VisibleRows();
    if (m_Selected < m_Scroll)
        m_Scroll = m_Selected;
    if (m_Selected >= m_Scroll + visible)
        m_Scroll = m_Selected - visible + 1;
}

void ObjectTreeState::SelectInstance(int index)
{
    for (size_t row = 0; row < m_Rows.size(); ++row)
    {
        if (m_Rows[row].m_Index == index)
        {
            Select(static_cast<int>(row));
            return;
        }
    }
}

void ObjectTreeState::Update()
{
    if (IsKeyPressed(KEY_ESCAPE))
    {
        g_StateMachine->MakeStateTransition(STATE_TITLESTATE);
        return;
    }
    if (!m_DataLoaded || m_Rows.empty())
        return;

    const auto& nodes = g_starflightData.Instances();
    const Row current = m_Rows[static_cast<size_t>(m_Selected)];
    const int visible = VisibleRows();

    int target = m_Selected;
    if (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP))
        target -= 1;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN))
        target += 1;
    if (IsKeyPressed(KEY_PAGE_UP) || IsKeyPressedRepeat(KEY_PAGE_UP))
        target -= visible;
    if (IsKeyPressed(KEY_PAGE_DOWN) || IsKeyPressedRepeat(KEY_PAGE_DOWN))
        target += visible;
    if (IsKeyPressed(KEY_HOME))
        target = 0;
    if (IsKeyPressed(KEY_END))
        target = static_cast<int>(m_Rows.size()) - 1;

    // The wheel scrolls whichever panel the mouse is over; [ and ] scroll the details.
    Vector2 mouse = GetMousePosition();
    const float inputScale = g_Engine->GetInputScale();
    if (inputScale > 0.0f)
    {
        mouse.x /= inputScale;
        mouse.y /= inputScale;
    }
    const bool overDetails = mouse.x >= kListX + kListWidth;
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f && !overDetails)
        target += (wheel > 0.0f) ? -3 : 3;
    if (wheel != 0.0f && overDetails)
        m_DetailScroll = std::max(0, m_DetailScroll + ((wheel > 0.0f) ? -3 : 3));
    if (IsKeyPressed(KEY_LEFT_BRACKET) || IsKeyPressedRepeat(KEY_LEFT_BRACKET))
        m_DetailScroll = std::max(0, m_DetailScroll - visible / 2);
    if (IsKeyPressed(KEY_RIGHT_BRACKET) || IsKeyPressedRepeat(KEY_RIGHT_BRACKET))
        m_DetailScroll += visible / 2;

    if (target != m_Selected)
    {
        Select(target);
        return;
    }

    // Right / Enter opens a record; Left closes it, or moves up to its parent.
    if ((IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_ENTER)) && current.m_HasChildren)
    {
        m_Expanded[static_cast<size_t>(current.m_Index)] = IsKeyPressed(KEY_ENTER)
            ? !m_Expanded[static_cast<size_t>(current.m_Index)]
            : 1;
        RebuildRows();
        return;
    }
    if (IsKeyPressed(KEY_LEFT))
    {
        if (current.m_HasChildren && m_Expanded[static_cast<size_t>(current.m_Index)])
        {
            m_Expanded[static_cast<size_t>(current.m_Index)] = 0;
            RebuildRows();
        }
        else if (nodes[static_cast<size_t>(current.m_Index)].parent >= 0)
        {
            SelectInstance(nodes[static_cast<size_t>(current.m_Index)].parent);
        }
        return;
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        if (mouse.x >= kListX && mouse.x < kListX + kListWidth && mouse.y >= kListY)
        {
            const int row = m_Scroll + static_cast<int>((mouse.y - kListY) / LineHeight());
            if (row < static_cast<int>(m_Rows.size()))
            {
                // Clicking the selected row toggles it open or closed.
                if (row == m_Selected && m_Rows[static_cast<size_t>(row)].m_HasChildren)
                {
                    const size_t index = static_cast<size_t>(m_Rows[static_cast<size_t>(row)].m_Index);
                    m_Expanded[index] = !m_Expanded[index];
                    RebuildRows();
                }
                else
                {
                    Select(row);
                }
            }
        }
    }
}

std::vector<std::string> ObjectTreeState::DescribeSelected() const
{
    std::vector<std::string> lines;
    if (m_Rows.empty())
        return lines;

    const Starflight::DataArchive& data = g_starflightData;
    const int index = m_Rows[static_cast<size_t>(m_Selected)].m_Index;
    const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(index)];
    const uint8_t* bytes = data.InstanceBytes(node);
    const int size = data.InstanceSize(node);
    const Starflight::ClassLayout* layout = Starflight::FindClassLayout(node.classId);

    lines.push_back(data.ClassName(node.classId) + Format("  (class 0x%02X)", node.classId));
    if (node.classId == Starflight::kClassMessage)
        lines.push_back(Format("Offset 0x%05X   size %d bytes", node.offset, size));
    else
        lines.push_back(Format("Offset 0x%05X   size %d bytes   species %d", node.offset, size, node.species));
    lines.push_back(Format("Next 0x%05X   prev 0x%05X   child 0x%05X", node.sib, node.prev, node.children));
    lines.push_back(Format("Depth %d   children %d", node.depth, static_cast<int>(data.Children(index).size())));
    if (layout && layout->note[0])
    {
        for (const std::string& line : WrapText(layout->note, m_TextWidth))
            lines.push_back(line);
    }
    lines.push_back("");
    if (!bytes)
        return lines;

    if (node.classId == Starflight::kClassString || node.classId == Starflight::kClassMessage)
    {
        int textOffset = node.offset;
        if (node.classId == Starflight::kClassMessage)
        {
            textOffset = data.MessageTextOffset(node);
            lines.push_back(Format("Text at 0x%05X:", textOffset));
        }
        else
        {
            lines.push_back(data.IsCompressedString(node) ? "Compressed text:" : "Plain text:");
        }
        for (const std::string& line : WrapText(data.StringText(textOffset), m_TextWidth))
            lines.push_back(line);
        lines.push_back("");
    }
    if (node.classId == Starflight::kClassPlanet)
    {
        for (const Starflight::Planet& planet : data.Planets())
        {
            if (planet.instanceOffset == node.offset)
            {
                lines.push_back(Format("At %d, %d   orbit %d   terrain seed 0x%04X",
                                       planet.x, planet.y, planet.orbit, planet.seed));
                lines.push_back("");
                break;
            }
        }
    }

    const std::vector<Starflight::FieldDef> fields = Starflight::InstanceFieldsFor(data, node);
    if (!fields.empty())
    {
        lines.push_back("Fields:");
        AddFieldLines(lines, fields, bytes, m_TextWidth);
        lines.push_back("");
    }

    // The class record this instance's species picks.
    if (layout && layout->speciesIsRecord)
    {
        const uint8_t* record = data.RecordBytes(node.classId, node.species);
        if (record)
        {
            lines.push_back(Format("Record %d of ", node.species) + data.ClassName(node.classId) + ":");
            AddFieldLines(lines, Starflight::RecordFieldsFor(data, node.classId), record, m_TextWidth);
            lines.push_back("");
        }
    }

    // Hex dump of the whole record, header included.
    for (int at = 0; at < size; at += kHexBytesPerLine)
    {
        std::string line = Format("%04X:", at);
        for (int i = at; i < std::min(size, at + kHexBytesPerLine); ++i)
            line += Format(" %02X", bytes[i]);
        lines.push_back(line);
    }
    return lines;
}

void ObjectTreeState::Draw()
{
    ClearBackground(Color{ 8, 10, 20, 255 });

    const float screenW = static_cast<float>(g_Engine->m_RenderWidth);
    const float screenH = static_cast<float>(g_Engine->m_RenderHeight);
    const float lineH = LineHeight();

    DrawOutlinedText(g_font, "OBJECT TREE", Vector2{ 8.0f, 6.0f }, g_fontDrawSize, 1, kTitle);

    if (!m_DataLoaded)
    {
        DrawOutlinedText(g_smallFont, m_Status, Vector2{ 8.0f, 40.0f }, g_smallFontDrawSize, 1, RED);
        DrawOutlinedText(g_smallFont, "ESC: return to title", Vector2{ 8.0f, screenH - kFooterHeight }, g_smallFontDrawSize, 1, LIGHTGRAY);
        return;
    }

    const auto& nodes = g_starflightData.Instances();
    char count[64];
    std::snprintf(count, sizeof(count), "%zu records", nodes.size());
    DrawOutlinedText(g_smallFont, count, Vector2{ 100.0f, 8.0f }, g_smallFontDrawSize, 1, kText);

    // Tree list.
    const int visible = VisibleRows();
    DrawPanel(kListX, kListY - 2.0f, kListWidth, lineH * static_cast<float>(visible) + 4.0f);
    BeginScissorMode(static_cast<int>(kListX), static_cast<int>(kListY - 2.0f), static_cast<int>(kListWidth),
                     static_cast<int>(lineH * static_cast<float>(visible) + 4.0f));
    for (int i = 0; i < visible; ++i)
    {
        const int row = m_Scroll + i;
        if (row >= static_cast<int>(m_Rows.size()))
            break;

        const Row& entry = m_Rows[static_cast<size_t>(row)];
        const Starflight::InstanceNode& node = nodes[static_cast<size_t>(entry.m_Index)];
        const float y = kListY + lineH * static_cast<float>(i);
        if (row == m_Selected)
            DrawRectangle(static_cast<int>(kListX + 1), static_cast<int>(y), static_cast<int>(kListWidth - 2), static_cast<int>(lineH), kHighlight);

        std::string label = entry.m_HasChildren ? (m_Expanded[static_cast<size_t>(entry.m_Index)] ? "- " : "+ ") : "  ";
        label += g_starflightData.ClassName(node.classId);
        // A message's species byte is the low byte of its text link, not a species.
        if (node.classId != Starflight::kClassMessage)
            label += Format(" %d", node.species);
        if (node.classId == Starflight::kClassString)
            label += " \"" + g_starflightData.StringText(node.offset) + "\"";
        else if (node.classId == Starflight::kClassMessage)
            label += " \"" + g_starflightData.StringText(g_starflightData.MessageTextOffset(node)) + "\"";

        DrawOutlinedText(g_smallFont, label, Vector2{ kListX + 4.0f + kIndent * static_cast<float>(node.depth), y },
                         g_smallFontDrawSize, 1, row == m_Selected ? WHITE : kText);
    }
    EndScissorMode();

    // Details of the selected record.
    const float detailX = kListX + kListWidth + 8.0f;
    const float detailW = screenW - detailX - 8.0f;
    DrawPanel(detailX, kListY - 2.0f, detailW, lineH * static_cast<float>(visible) + 4.0f);
    m_TextWidth = detailW - 8.0f;
    const std::vector<std::string> lines = DescribeSelected();
    const int lineCount = static_cast<int>(lines.size());
    m_DetailScroll = std::clamp(m_DetailScroll, 0, std::max(0, lineCount - visible));
    for (int i = 0; i < visible && m_DetailScroll + i < lineCount; ++i)
    {
        const int line = m_DetailScroll + i;
        DrawOutlinedText(g_smallFont, lines[static_cast<size_t>(line)],
                         Vector2{ detailX + 4.0f, kListY + lineH * static_cast<float>(i) },
                         g_smallFontDrawSize, 1, line == 0 ? WHITE : kText);
    }
    if (lineCount > visible)
    {
        const std::string where = Format("%d-%d of %d", m_DetailScroll + 1,
                                         std::min(lineCount, m_DetailScroll + visible), lineCount);
        const float w = MeasureTextEx(*g_smallFont, where.c_str(), g_smallFontDrawSize, 1).x;
        DrawOutlinedText(g_smallFont, where, Vector2{ detailX + detailW - w - 4.0f, 8.0f },
                         g_smallFontDrawSize, 1, LIGHTGRAY);
    }

    DrawOutlinedText(g_smallFont, "Up/Down: select   Right/Enter: open   Left: close   [ ]: scroll details   ESC: title",
                     Vector2{ 8.0f, screenH - kFooterHeight + 2.0f }, g_smallFontDrawSize, 1, LIGHTGRAY);
}
