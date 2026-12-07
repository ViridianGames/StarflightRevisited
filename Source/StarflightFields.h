#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Field layouts for every Starflight 1 class that holds data.
//
// Instance fields (IFIELDs in the original source) live in INSTANCE records in
// the object tree; their offsets count from the start of the record, header
// included, so the first data byte is at 11 (0x0B). Record fields (AFIELDs)
// live in a class's fixed-size records ("files" in the original source); an
// instance's species byte is usually its record number.
//
// Offsets and sizes come from the field definitions in the shipped game.
// Names are the original ones where the original source or the game's own
// dictionary gives them; meanings come from how the game's code uses them.

namespace Starflight {

class DataArchive;
struct InstanceNode;

enum class FieldType
{
    Unsigned,     // little-endian, 1 to 4 bytes
    Signed,       // little-endian, 1 or 2 bytes
    Mask,         // bit mask, shown in hex
    Link,         // 24-bit STARB offset of another instance
    Double,       // Forth double: high 16-bit cell first, then the low cell
    Text,         // fixed-width ASCII, padded with spaces (or dots)
    CountedText,  // length byte, then the characters
    Token,        // 3-byte vocabulary token (word lists not decoded yet)
    RecordRef,    // record number in another class's records
    Enum,         // small number with names
    Bytes,        // raw bytes
};

struct EnumDef
{
    int first = 0;
    std::vector<const char*> names;
};

struct FieldDef
{
    int offset = 0;
    int size = 1;
    FieldType type = FieldType::Unsigned;
    const char* name = "";
    const char* meaning = "";
    const EnumDef* enumDef = nullptr;   // FieldType::Enum
    int targetClass = -1;               // FieldType::RecordRef
};

struct ClassLayout
{
    int classId = 0;
    const char* note = "";                // what the class is
    const char* species = "";             // what the species byte means
    bool speciesIsRecord = false;         // species = record number in this class's records
    std::vector<FieldDef> instanceFields; // offsets from the start of the instance record
    std::vector<FieldDef> recordFields;   // offsets from the start of a record
};

// nullptr if nothing is known about the class beyond its header.
const ClassLayout* FindClassLayout(int classId);
const std::vector<ClassLayout>& AllClassLayouts();

// The fields of a range, in offset order, with every byte from 'begin' up to
// 'end' accounted for: bytes no field covers come back as unnamed Bytes fields.
std::vector<FieldDef> CoverRange(const std::vector<FieldDef>& fields, int begin, int end);

// The instance's data fields (bytes 11 onward; MESSAGE and NOTICE fields that
// overlap the species byte start at 10). Empty for STRING, which is variable.
std::vector<FieldDef> InstanceFieldsFor(const DataArchive& data, const InstanceNode& node);
// All fields of one record of a class.
std::vector<FieldDef> RecordFieldsFor(const DataArchive& data, int classId);

// The value of a field as text. 'bytes' points at the field's first byte.
std::string FormatField(const DataArchive& data, const FieldDef& field, const uint8_t* bytes);
// A record's name: its first text field, trimmed. Empty if it has none.
std::string RecordName(const DataArchive& data, int classId, int record);

} // namespace Starflight
