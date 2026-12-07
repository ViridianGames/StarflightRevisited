// Print Starflight's INSTANCE object tree from STARA/STARB.
//
//   dump_instances <data dir>            summary: counts per class + layout check
//   dump_instances <data dir> --tree     the whole tree, one record per line
//   dump_instances <data dir> --text     every string's text, with its offset
//   dump_instances <data dir> --fields   every record of the tree with its fields decoded
//   dump_instances <data dir> --records  every class record ("file" record) decoded
//   dump_instances <data dir> --unknown  per class, the bytes no known field covers
//
// The layout check confirms that every record's size (header + its class's
// data length, or a STRING's own count) ends before the next record starts.

#include "../StarflightData.h"
#include "../StarflightFields.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace
{
    std::string Describe(const Starflight::DataArchive& archive, const Starflight::InstanceNode& node)
    {
        std::string text = archive.ClassName(node.classId);
        char buf[64];
        std::snprintf(buf, sizeof(buf), " sp=%d @0x%05x size=%d", node.species, node.offset, archive.InstanceSize(node));
        text += buf;

        if (node.classId == Starflight::kClassString)
            text += "  \"" + archive.StringText(node.offset) + "\"";
        else if (node.classId == Starflight::kClassMessage)
            text += "  \"" + archive.StringText(archive.MessageTextOffset(node)) + "\"";
        return text;
    }

    void PrintFields(const Starflight::DataArchive& archive, const std::vector<Starflight::FieldDef>& fields,
                     const uint8_t* bytes)
    {
        for (const auto& field : fields)
        {
            std::printf("    %02X %-22s %s", field.offset, field.name[0] ? field.name : "?",
                        Starflight::FormatField(archive, field, bytes + field.offset).c_str());
            if (field.meaning[0])
                std::printf("   (%s)", field.meaning);
            std::printf("\n");
        }
    }

    // A field nobody has decoded yet: bytes no definition covers.
    bool IsUnknown(const Starflight::FieldDef& field)
    {
        return field.name[0] == 0 && field.type == Starflight::FieldType::Bytes;
    }

    void PrintTree(const Starflight::DataArchive& archive, int index)
    {
        const auto& node = archive.Instances()[static_cast<size_t>(index)];
        std::printf("%*s%s\n", node.depth * 2, "", Describe(archive, node).c_str());
        for (int child : archive.Children(index))
            PrintTree(archive, child);
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: %s <data dir> [--tree | --text | --fields | --records | --unknown]\n", argv[0]);
        return 1;
    }

    Starflight::DataArchive archive;
    if (!archive.LoadFromDirectory(argv[1]))
    {
        std::fprintf(stderr, "Error: %s\n", archive.LastError().c_str());
        return 1;
    }

    const auto& nodes = archive.Instances();
    const bool tree = (argc > 2 && std::strcmp(argv[2], "--tree") == 0);
    const bool text = (argc > 2 && std::strcmp(argv[2], "--text") == 0);
    const bool fields = (argc > 2 && std::strcmp(argv[2], "--fields") == 0);
    const bool records = (argc > 2 && std::strcmp(argv[2], "--records") == 0);
    const bool unknown = (argc > 2 && std::strcmp(argv[2], "--unknown") == 0);
    if (fields)
    {
        for (const auto& node : nodes)
        {
            std::printf("%s\n", Describe(archive, node).c_str());
            PrintFields(archive, Starflight::InstanceFieldsFor(archive, node), archive.InstanceBytes(node));
        }
        return 0;
    }
    if (records)
    {
        for (const auto& layout : Starflight::AllClassLayouts())
        {
            const int count = archive.RecordCount(layout.classId);
            if (count == 0 || layout.recordFields.empty())
                continue;
            std::printf("== 0x%02x %s: %d records of %d bytes\n", layout.classId,
                        archive.ClassName(layout.classId).c_str(), count, archive.RecordSize(layout.classId));
            const auto recordFields = Starflight::RecordFieldsFor(archive, layout.classId);
            for (int record = 0; record < count; ++record)
            {
                std::printf("  record %d\n", record);
                PrintFields(archive, recordFields, archive.RecordBytes(layout.classId, record));
            }
        }
        return 0;
    }
    if (unknown)
    {
        // Per class: unknown bytes, and how many records hold something other
        // than the blank fill (0x00 or 0x20) in them.
        std::map<int, std::pair<int, int>> instanceGaps; // class -> (bytes, records with data)
        std::map<int, int> instances;
        for (const auto& node : nodes)
        {
            const uint8_t* bytes = archive.InstanceBytes(node);
            int gapBytes = 0;
            bool hasData = false;
            for (const auto& field : Starflight::InstanceFieldsFor(archive, node))
            {
                if (!IsUnknown(field))
                    continue;
                gapBytes += field.size;
                for (int i = 0; i < field.size; ++i)
                    hasData = hasData || (bytes[field.offset + i] != 0 && bytes[field.offset + i] != 0x20);
            }
            instances[node.classId]++;
            if (gapBytes > 0)
            {
                instanceGaps[node.classId].first = gapBytes;
                instanceGaps[node.classId].second += hasData ? 1 : 0;
            }
        }
        std::printf("Instance classes (unknown bytes per record, records with data in them):\n");
        for (const auto& entry : instanceGaps)
            std::printf("  0x%02x %-14s %3d bytes  %4d of %4d records\n", entry.first,
                        archive.ClassName(entry.first).c_str(), entry.second.first, entry.second.second,
                        instances[entry.first]);

        std::printf("Class records:\n");
        for (const auto& layout : Starflight::AllClassLayouts())
        {
            const int count = archive.RecordCount(layout.classId);
            if (count == 0)
                continue;
            int gapBytes = 0;
            int withData = 0;
            const auto recordFields = Starflight::RecordFieldsFor(archive, layout.classId);
            for (int record = 0; record < count; ++record)
            {
                const uint8_t* bytes = archive.RecordBytes(layout.classId, record);
                bool hasData = false;
                gapBytes = 0;
                for (const auto& field : recordFields)
                {
                    if (!IsUnknown(field))
                        continue;
                    gapBytes += field.size;
                    for (int i = 0; i < field.size; ++i)
                        hasData = hasData || (bytes[field.offset + i] != 0 && bytes[field.offset + i] != 0x20);
                }
                withData += hasData ? 1 : 0;
            }
            if (gapBytes > 0)
                std::printf("  0x%02x %-14s %3d bytes  %4d of %4d records\n", layout.classId,
                            archive.ClassName(layout.classId).c_str(), gapBytes, withData, count);
        }
        return 0;
    }
    if (text)
    {
        // Strings in the tree, then the message texts, which are stored apart.
        for (const auto& node : nodes)
        {
            if (node.classId == Starflight::kClassString)
                std::printf("0x%05x %s\n", node.offset, archive.StringText(node.offset).c_str());
        }
        for (const auto& node : nodes)
        {
            const int at = archive.MessageTextOffset(node);
            if (at != 0)
                std::printf("0x%05x %s\n", at, archive.StringText(at).c_str());
        }
        return 0;
    }
    if (tree)
    {
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            if (nodes[i].parent < 0)
                PrintTree(archive, static_cast<int>(i));
        }
        return 0;
    }

    std::map<int, int> perClass;
    for (const auto& node : nodes)
        perClass[node.classId]++;

    std::printf("%zu records\n", nodes.size());
    for (const auto& entry : perClass)
        std::printf("  0x%02x %-14s %5d  (%d bytes each)\n", entry.first, archive.ClassName(entry.first).c_str(),
                    entry.second, Starflight::kInstanceHeaderSize + archive.ClassDataSize(entry.first));

    // Layout check: sorted by offset, no record may run into the next one.
    std::vector<const Starflight::InstanceNode*> byOffset;
    for (const auto& node : nodes)
        byOffset.push_back(&node);
    std::sort(byOffset.begin(), byOffset.end(),
              [](const Starflight::InstanceNode* a, const Starflight::InstanceNode* b) { return a->offset < b->offset; });

    int overlaps = 0;
    for (size_t i = 0; i + 1 < byOffset.size(); ++i)
    {
        const int end = byOffset[i]->offset + archive.InstanceSize(*byOffset[i]);
        if (end > byOffset[i + 1]->offset)
        {
            if (overlaps < 10)
                std::printf("  overlap: %s runs into %s\n", Describe(archive, *byOffset[i]).c_str(),
                            Describe(archive, *byOffset[i + 1]).c_str());
            ++overlaps;
        }
    }
    std::printf("Layout check: %d overlapping records\n", overlaps);
    return overlaps == 0 ? 0 : 2;
}
