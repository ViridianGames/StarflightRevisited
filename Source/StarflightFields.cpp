#include "StarflightFields.h"

#include "StarflightData.h"

#include <algorithm>
#include <cstdio>

namespace Starflight {

namespace
{
    using T = FieldType;

    const EnumDef kSurfaceTypes{ 1, { "gas", "liquid", "frozen", "molten", "rock" } };
    const EnumDef kTemperatures{ 0, { "sub-arctic", "arctic", "temperate", "tropical", "searing", "inferno" } };
    const EnumDef kVesselClasses{ 0, { "undefined", "transport", "scout", "warship" } };
    const EnumDef kPersonalities{ 1, { "Elowan", "Gazurtoid", "Mechan", "Mysterion", "Nomad", "Spemin", "Thrynn",
                                       "Velox", "Uhlek", "Velox probe", "Minstrel", "captain", "science officer",
                                       "navigator", "engineer", "communications officer", "doctor", "Enterprise",
                                       "derelict", "starport", "Interstel police" } };

    constexpr int kClassBankTrans = 0x0e;
    constexpr int kClassCrewmember = 0x10;
    constexpr int kClassVessel = 0x19;
    constexpr int kClassElement = 0x1a;
    constexpr int kClassAnalyzeText = 0x39;

    // Generic instance fields, from the kernel's own definitions. Classes that
    // keep a quantity or a position list them.
    FieldDef Qty(const char* meaning = "quantity") { return { 0x0b, 2, T::Unsigned, "INST-QTY", meaning }; }
    FieldDef InstX(const char* meaning = "x position") { return { 0x0d, 2, T::Signed, "INST-X", meaning }; }
    FieldDef InstY(const char* meaning = "y position") { return { 0x0f, 2, T::Signed, "INST-Y", meaning }; }

    std::vector<ClassLayout> BuildLayouts()
    {
        std::vector<ClassLayout> layouts;

        layouts.push_back({ 0x0b, "Container: a box groups other instances. Its record is the box's name.",
                            "box name record", true,
                            {
                                { 0x11, 2, T::Unsigned, "CONTENT-VOL", "volume of what the box holds (cubic meters)" },
                            },
                            {
                                { 0x00, 16, T::Text, "BOX-NAME", "name of the box" },
                            } });

        layouts.push_back({ 0x0d, "The player's bank account.", "", false,
                            {
                                { 0x0b, 4, T::Double, "MASTERBALANCE", "account balance (MU)" },
                                { 0x0f, 4, T::Double, "BALANCE", "second balance figure (MU)" },
                                { 0x13, 1, T::Unsigned, "TFLAG", "transaction flag" },
                            },
                            {} });

        layouts.push_back({ kClassBankTrans, "One bank transaction. Its record is the transaction's description.",
                            "transaction type record", true,
                            {
                                { 0x0b, 4, T::Double, "T-AMT", "amount (MU)" },
                                { 0x0f, 2, T::Unsigned, "T-DATE", "stardate of the transaction" },
                            },
                            {
                                { 0x00, 19, T::CountedText, "TRANSTEXT", "transaction description" },
                            } });

        layouts.push_back({ kClassCrewmember, "A crew member (instance) and a race's attributes (record).", "", false,
                            {
                                { 0x0b, 15, T::CountedText, "^NAME", "crew member's name" },
                                { 0x1a, 1, T::Unsigned, "^SCI", "science skill" },
                                { 0x1b, 1, T::Unsigned, "^NAV", "navigation skill" },
                                { 0x1c, 1, T::Unsigned, "^ENG", "engineering skill" },
                                { 0x1d, 1, T::Unsigned, "^CMC", "communications skill" },
                                { 0x1e, 1, T::Unsigned, "^MED", "medical skill" },
                                { 0x1f, 1, T::Unsigned, "^VIT", "vitality (health)" },
                                { 0x20, 2, T::Unsigned, "^STA", "status: bit 0 on file, bit 1 dead (the race is the species)" },
                                { 0x22, 1, T::Unsigned, "CREWFILE#", "personnel file number (0-24)" },
                            },
                            {
                                { 0x00, 8, T::CountedText, "^RACE", "race name" },
                                { 0x08, 1, T::Unsigned, "^SCI-B", "starting science skill" },
                                { 0x09, 1, T::Unsigned, "^NAV-B", "starting navigation skill" },
                                { 0x0a, 1, T::Unsigned, "^ENG-B", "starting engineering skill" },
                                { 0x0b, 1, T::Unsigned, "^CMC-B", "starting communications skill" },
                                { 0x0c, 1, T::Unsigned, "^MED-B", "starting medical skill" },
                                { 0x0d, 1, T::Unsigned, "^SCI-M", "maximum science skill" },
                                { 0x0e, 1, T::Unsigned, "^NAV-M", "maximum navigation skill" },
                                { 0x0f, 1, T::Unsigned, "^ENG-M", "maximum engineering skill" },
                                { 0x10, 1, T::Unsigned, "^CMC-M", "maximum communications skill" },
                                { 0x11, 1, T::Unsigned, "^MED-M", "maximum medical skill" },
                                { 0x12, 1, T::Unsigned, "^LRN", "learning rate" },
                                { 0x13, 1, T::Unsigned, "^DUR", "durability" },
                            } });

        layouts.push_back({ 0x11, "Which crew member holds each post.", "", false,
                            {
                                { 0x11, 3, T::Link, "CAPTAIN", "captain" },
                                { 0x14, 3, T::Link, "SCI-OFF", "science officer" },
                                { 0x17, 3, T::Link, "NAVIGATOR", "navigator" },
                                { 0x1a, 3, T::Link, "ENGINEER", "engineer" },
                                { 0x1d, 3, T::Link, "COMM-OFF", "communications officer" },
                                { 0x20, 3, T::Link, "DOCTOR", "doctor" },
                            },
                            {} });

        layouts.push_back({ 0x14, "The player's ship. Each system is a pair: condition, then class.", "", false,
                            {
                                InstX("ship x (XSHIP in the source)"),
                                InstY("ship y (YSHIP in the source)"),
                                { 0x11, 1, T::Unsigned, "%ARMOR", "armor condition (%)" },
                                { 0x12, 1, T::Unsigned, "%ACLASS", "armor class (0-5)" },
                                { 0x13, 1, T::Unsigned, "%ENGINE", "engine condition (%)" },
                                { 0x14, 1, T::Unsigned, "engine class", "engine class" },
                                { 0x15, 1, T::Unsigned, "%SENSORS", "sensor condition (%)" },
                                { 0x16, 1, T::Unsigned, "sensor class", "sensor class" },
                                { 0x17, 1, T::Unsigned, "%COMMUNICATION", "communications condition (%)" },
                                { 0x18, 1, T::Unsigned, "comm class", "communications class" },
                                { 0x19, 1, T::Unsigned, "%SHIELD", "shield condition (%)" },
                                { 0x1a, 1, T::Unsigned, "%SCLASS", "shield class (0-5)" },
                                { 0x1b, 1, T::Unsigned, "%MISSILE", "missile launcher condition (%)" },
                                { 0x1c, 1, T::Unsigned, "missile class", "missile class (0-5)" },
                                { 0x1d, 1, T::Unsigned, "%LASER", "laser condition (%)" },
                                { 0x1e, 1, T::Unsigned, "laser class", "laser class (0-5)" },
                                { 0x1f, 2, T::Unsigned, "%PODS", "cargo pods" },
                                { 0x21, 2, T::Unsigned, "%FPODS", "FPODS in the source" },
                                { 0x23, 2, T::Unsigned, "%HOLD", "HOLD in the source" },
                                { 0x25, 2, T::Unsigned, "%ACC", "acceleration" },
                                { 0x27, 2, T::Unsigned, "%MASS", "mass (metric tons)" },
                                { 0x29, 7, T::Bytes, "%REPAIR", "repair state of the ship's systems" },
                                { 0x30, 2, T::Unsigned, "SCNT", "SCNT in the game's dictionary" },
                                { 0x32, 2, T::Unsigned, "ACNT", "ACNT in the game's dictionary" },
                                { 0x34, 15, T::Text, "%NAME", "ship's name" },
                                { 0x43, 2, T::Unsigned, "%CARGO", "cargo" },
                                { 0x45, 4, T::Bytes, "%STATUS", "status" },
                                { 0x49, 1, T::Unsigned, "%HEADING", "heading" },
                            },
                            {} });

        layouts.push_back({ kClassStarsystem, "A star system on the galaxy map; its planets are its children.",
                            "star type", false,
                            {
                                { 0x0b, 2, T::Signed, "FLAREDATE", "stardate of the star's flare" },
                                InstX("galaxy x, times 8"),
                                InstY("galaxy y, times 8"),
                                { 0x11, 1, T::Mask, "ORBIT-MASK", "orbits that have a planet (bit 0 = orbit 1)" },
                                { 0x12, 1, T::Mask, "logged orbits", "orbits the player has logged" },
                            },
                            {} });

        layouts.push_back({ kClassVessel, "A ship in an encounter (instance) and a ship design (record).",
                            "ship design record", true,
                            {
                                { 0x0b, 1, T::Unsigned, "orientation", "facing, in eighths of a turn" },
                                { 0x0c, 1, T::Unsigned, "speed", "speed, from the design's acceleration" },
                                InstX(),
                                InstY(),
                                { 0x11, 1, T::Unsigned, "manoeuvre", "manoeuvre state (3 = approaching)" },
                                { 0x12, 2, T::Unsigned, "armor left", "armor points left (debris: element types)" },
                                { 0x14, 2, T::Unsigned, "shield left", "shield points left" },
                            },
                            {
                                { 0x00, 1, T::Enum, "VES-PERSONALITY", "whose ship", &kPersonalities },
                                { 0x01, 3, T::Unsigned, "VES-BLT", "address of the ship's picture" },
                                { 0x04, 1, T::Enum, "VES-CLASS", "kind of ship", &kVesselClasses },
                                { 0x05, 1, T::Unsigned, "VES-POWER", "power" },
                                { 0x06, 1, T::Unsigned, "VES-ACCEL", "acceleration" },
                                { 0x07, 2, T::Unsigned, "VES-MASS", "mass (metric tons)" },
                                { 0x09, 2, T::Unsigned, "VES-MTEMP", "maximum hull temperature" },
                                { 0x0b, 1, T::Unsigned, "VES-FIRERT", "firing rate (3 fastest, 7 slowest)" },
                                { 0x0c, 2, T::Unsigned, "VES-ARMORPTS", "armor points" },
                                { 0x0e, 2, T::Unsigned, "VES-SHIELDPTS", "shield points" },
                                { 0x10, 1, T::Unsigned, "VES-?MISSILEHITS", "can be hit by missiles" },
                                { 0x11, 1, T::Unsigned, "VES-?LASERHITS", "can be hit by lasers" },
                                { 0x12, 1, T::Unsigned, "VES-LASER", "laser class" },
                                { 0x13, 1, T::Unsigned, "VES-MISSILE", "missile class" },
                                { 0x14, 1, T::Unsigned, "VES-PLASMA", "has a plasma weapon" },
                                { 0x15, 1, T::RecordRef, "VES-ELEMENT1", "debris element 1", nullptr, kClassElement },
                                { 0x16, 1, T::RecordRef, "VES-ELEMENT2", "debris element 2", nullptr, kClassElement },
                                { 0x17, 1, T::RecordRef, "VES-ELEMENT3", "debris element 3", nullptr, kClassElement },
                                { 0x18, 1, T::Unsigned, "VES-DEBRISE", "endurium in the debris" },
                                { 0x19, 1, T::Unsigned, "VES-DEBRIS1", "amount of element 1" },
                                { 0x1a, 1, T::Unsigned, "VES-DEBRIS2", "amount of element 2" },
                                { 0x1b, 1, T::Unsigned, "VES-DEBRIS3", "amount of element 3" },
                                { 0x1c, 1, T::Unsigned, "VES-DIRECTIONAL", "picture depends on facing" },
                                { 0x1d, 42, T::Bytes, "VES-READINGS",
                                  "7 sensor blobs of 6 bytes: ?life ?circle x/ctr y/ctr x/r y" },
                            } });

        layouts.push_back({ kClassElement, "Minerals: an instance is an amount of one element.", "element record", true,
                            {
                                Qty("amount"),
                                InstX(),
                                InstY(),
                            },
                            {
                                { 0x00, 16, T::Text, "ELEM-NAME", "element name" },
                                { 0x10, 2, T::Unsigned, "ELEM-VAL", "value per cubic meter (MU)" },
                                { 0x12, 1, T::Unsigned, "ELEM-MW", "molecular weight (source name; not read by the game)" },
                                { 0x13, 1, T::Unsigned, "", "not read by the game" },
                                { 0x15, 2, T::Unsigned, "ELEM-BOILING", "boiling point (source name; not read by the game)" },
                            } });

        layouts.push_back({ kClassMessage,
                            "A message. Its text is a STRING stored just before it, outside the tree.",
                            "low byte of the text link", false,
                            {
                                { 0x0a, 3, T::Link, "text", "the message's STRING" },
                                InstX(),
                                InstY(),
                                { 0x11, 2, T::Unsigned, "INST-VAL", "value" },
                                { 0x15, 3, T::Link, "link", "a STARB offset; in this data one byte before an ENCOUNTER" },
                            },
                            {} });

        layouts.push_back({ 0x1c, "Artifacts: an instance is one artifact found somewhere.", "artifact record", true,
                            {
                                Qty(),
                                InstX(),
                                InstY(),
                            },
                            {
                                { 0x00, 24, T::Text, "ART-NAME", "artifact name" },
                                { 0x18, 1, T::RecordRef, "ART-TEXT", "analysis text", nullptr, kClassAnalyzeText },
                                { 0x19, 2, T::Unsigned, "ART-VOL", "volume (cubic meters)" },
                                { 0x1b, 2, T::Unsigned, "ART-VAL", "value (MU)" },
                                { 0x1d, 1, T::Unsigned, "ART-ANLYZ", "analysed by the player" },
                            } });

        layouts.push_back({ kClassPlanet,
                            "A planet. The instance holds nothing; its record is the planet type. Bytes 12 on are "
                            "worked out when the player arrives (PLSET-OV) and are zero in the stored data.",
                            "planet type record", true,
                            {},
                            {
                                { 0x00, 1, T::Unsigned, "size class", "picks the mass range when the planet is set up" },
                                { 0x01, 1, T::Enum, "SURFTYPE", "predominant surface", &kSurfaceTypes },
                                { 0x02, 2, T::Unsigned, "PLAN-MASS", "mass (gives the gravity)" },
                                { 0x04, 1, T::Unsigned, "P-LSEED", "bio density (life seed; shown as BIO x 100/255)" },
                                { 0x05, 2, T::Unsigned, "region seed", "seed for the planet's regions and lifeforms" },
                                { 0x07, 2, T::Unsigned, "P-TSEED", "terrain seed (planet types 18 and up)" },
                                { 0x09, 1, T::Unsigned, "mineral density", "shown as MIN x 100/255" },
                                { 0x0a, 2, T::Bytes, "", "not read by the game" },
                                { 0x0c, 1, T::RecordRef, "mineral 1", "set at arrival", nullptr, kClassElement },
                                { 0x0d, 1, T::RecordRef, "mineral 2", "set at arrival", nullptr, kClassElement },
                                { 0x0e, 1, T::RecordRef, "mineral 3", "set at arrival", nullptr, kClassElement },
                                { 0x0f, 1, T::Enum, "coldest", "coldest temperature (set at arrival)", &kTemperatures },
                                { 0x10, 1, T::Enum, "warmest", "warmest temperature (set at arrival)", &kTemperatures },
                                { 0x11, 2, T::Unsigned, "ATMO.ACTIVITY", "weather (set at arrival)" },
                                { 0x13, 1, T::Unsigned, "ATMO.DENSITY", "atmospheric density (set at arrival)" },
                                { 0x14, 1, T::Unsigned, "", "set at arrival from the mass" },
                                { 0x15, 1, T::Unsigned, "", "set at arrival from the mass" },
                            } });

        layouts.push_back({ 0x23, "A starport notice.", "", false,
                            {
                                { 0x0a, 2, T::Unsigned, "date", "stardate the notice is posted (overlaps the species byte)" },
                            },
                            {} });

        layouts.push_back({ 0x24, "A planet the player logged for colonisation, and its evaluation.", "", false,
                            {
                                { 0x0a, 1, T::Unsigned, "value", "payment in thousands of MU (overlaps the species byte)" },
                                { 0x0b, 2, T::Unsigned, "date", "stardate logged" },
                                InstX("star system x"),
                                InstY("star system y"),
                                { 0x11, 2, T::Unsigned, "log number", "running count of logged planets" },
                                { 0x13, 1, T::Unsigned, "orbit", "orbit of the planet" },
                                { 0x14, 1, T::Mask, "problems", "reasons the planet is unsuitable; any bit rejects it" },
                                { 0x15, 15, T::Text, "name", "name the player gave the planet" },
                            },
                            {} });

        const std::vector<FieldDef> specimenFields = {
            Qty(),
            InstX(),
            InstY(),
            { 0x11, 2, T::Unsigned, "INST-VAL", "value" },
            { 0x13, 2, T::Unsigned, "INST-DATE", "stardate collected" },
            { 0x15, 1, T::Unsigned, "INST-STARX", "star system x" },
            { 0x16, 1, T::Unsigned, "INST-STARY", "star system y" },
            { 0x17, 1, T::Unsigned, "INST-PLAN#", "orbit" },
        };
        layouts.push_back({ 0x28, "A lifeform specimen the player collected.", "specimen kind record", true,
                            specimenFields,
                            {
                                { 0x00, 16, T::Text, "SPEC-NAME", "body shape" },
                            } });
        layouts.push_back({ 0x2b, "Bio data the player collected. Shares SPECIMEN's records.", "record", true,
                            specimenFields,
                            {
                                { 0x00, 16, T::Text, "BD-NAME", "body shape" },
                            } });

        layouts.push_back({ 0x29, "Ruins on a planet's surface.", "", false,
                            {
                                Qty(),
                                InstX(),
                                InstY(),
                            },
                            {} });

        layouts.push_back({ 0x2a, "The terrain vehicle.", "", false,
                            {
                                Qty(),
                                InstX(),
                                InstY(),
                                { 0x11, 1, T::Unsigned, "TV-WEAPON", "weapon" },
                            },
                            {} });

        layouts.push_back({ 0x2d, "A flux node: a hyperspace shortcut. Each node holds both ends.", "", false,
                            {
                                { 0x0b, 2, T::Signed, "DEST-X", "x of the other end, times 8" },
                                InstX("x of this end, times 8"),
                                InstY("y of this end, times 8"),
                                { 0x11, 2, T::Signed, "DEST-Y", "y of the other end, times 8" },
                            },
                            {} });

        layouts.push_back({ 0x2e, "A nebula on the galaxy map.", "", false,
                            {
                                Qty(),
                                InstX("galaxy x, times 8"),
                                InstY("galaxy y, times 8"),
                            },
                            {} });

        layouts.push_back({ 0x2f, "One line of the captain's log.", "", false,
                            {
                                { 0x0b, 36, T::Text, "log entry", "text" },
                            },
                            {} });

        layouts.push_back({ 0x32,
                            "When an alien may say the STRING below it. Postures and contexts are bit masks.",
                            "", false,
                            {
                                { 0x0b, 1, T::Mask, "LSC", "spatial contexts it can be said in" },
                                { 0x0c, 1, T::Mask, "LP", "postures it can be said in" },
                                { 0x0d, 1, T::Unsigned, "FC", "times said (the least used is picked)" },
                                { 0x0e, 1, T::Signed, "UA", "action or EDL change when said (127 / -127: actions)" },
                                { 0x0f, 1, T::Signed, "DEDLN", "EDL change when the player answers no" },
                                { 0x10, 1, T::Signed, "DEDLY", "EDL change when the player answers yes" },
                            },
                            {} });

        layouts.push_back({ 0x34,
                            "A race's conversation settings. EDL is the alien's emotional disposition level (0-100).",
                            "race", false,
                            {
                                { 0x0b, 1, T::Mask, "TC", "text colours" },
                                { 0x0c, 1, T::Unsigned, "T%", "how often they talk (%)" },
                                { 0x0d, 1, T::Unsigned, "CSF", "can surrender" },
                                { 0x12, 1, T::Unsigned, "BASE-EDL", "starting EDL" },
                                { 0x13, 1, T::Unsigned, "AET", "EDL threshold A (posture)" },
                                { 0x14, 1, T::Unsigned, "BET", "EDL threshold B (posture)" },
                                { 0x15, 1, T::Unsigned, "CET", "EDL threshold C (posture)" },
                                { 0x16, 1, T::Signed, "OPE", "EDL change when the player is obsequious" },
                                { 0x17, 1, T::Signed, "FPE", "EDL change when the player is friendly" },
                                { 0x18, 1, T::Signed, "HPE", "EDL change when the player is hostile" },
                                { 0x19, 1, T::Unsigned, "MSW", "syllables per alien word" },
                                { 0x1a, 3, T::Link, "VST-PTR", "the race's syllable table" },
                                { 0x1d, 1, T::Unsigned, "CPIC", "communications picture" },
                            },
                            {} });

        layouts.push_back({ 0x38, "A scrolling text, 38 characters per instance, chained.", "", false,
                            {
                                { 0x0b, 3, T::Link, "TEXT-CONT", "continuation" },
                                { 0x0e, 3, T::Link, "TEXT-INST", "the instance the text is about" },
                                { 0x11, 38, T::Text, "TEXT-TEXT", "text" },
                            },
                            {} });

        layouts.push_back({ kClassAnalyzeText, "Analysis texts for artifacts: 5 lines of 38 characters.", "", false, {},
                            {
                                { 0, 38, T::Text, "ANALYSIS 1", "" },
                                { 38, 38, T::Text, "ANALYSIS 2", "" },
                                { 76, 38, T::Text, "ANALYSIS 3", "" },
                                { 114, 38, T::Text, "ANALYSIS 4", "" },
                                { 152, 38, T::Text, "ANALYSIS 5", "" },
                            } });

        layouts.push_back({ 0x3a, "Button bar labels, one record per menu.", "", false, {},
                            {
                                { 0, 12, T::Text, "1BTN", "" },
                                { 12, 12, T::Text, "2BTN", "" },
                                { 24, 12, T::Text, "3BTN", "" },
                                { 36, 12, T::Text, "4BTN", "" },
                                { 48, 12, T::Text, "5BTN", "" },
                                { 60, 12, T::Text, "6BTN", "" },
                                { 72, 1, T::Unsigned, "#BTN", "number of buttons" },
                            } });

        layouts.push_back({ 0x3d, "An alien fleet in hyperspace.", "race", false,
                            {
                                { 0x0b, 1, T::Unsigned, "?HOME-PLANET", "fleet guards the race's home world" },
                                InstX("hyperspace x, times 8"),
                                InstY("hyperspace y, times 8"),
                                { 0x11, 1, T::Signed, "drift x", "offset from its position (-64 to 63)" },
                                { 0x12, 1, T::Signed, "drift y", "offset from its position (-64 to 63)" },
                                { 0x13, 1, T::Unsigned, "MAX#SHIPS", "most ships (255: no limit)" },
                                { 0x14, 1, T::Unsigned, "#SHIPS-DESTROYED", "ships destroyed" },
                                { 0x15, 1, T::Unsigned, "fleet size", "ships met: a random count from this minus 2 to plus 1" },
                                { 0x16, 1, T::RecordRef, "ship kind 4", "each ship is one of the non-zero kinds",
                                  nullptr, kClassVessel },
                                { 0x17, 1, T::RecordRef, "ship kind 3", "", nullptr, kClassVessel },
                                { 0x18, 1, T::RecordRef, "ship kind 2", "", nullptr, kClassVessel },
                                { 0x19, 1, T::RecordRef, "ship kind 1", "", nullptr, kClassVessel },
                                { 0x1b, 1, T::Unsigned, "active", "fleet can move and meet the player" },
                            },
                            {} });

        layouts.push_back({ 0x41, "Names of the kinds of objects on a planet's surface.", "", false, {},
                            {
                                { 0, 27, T::Text, "name", "" },
                            } });

        layouts.push_back({ 0x43, "Kinds of planet region (instances get hooked to planets).", "", false,
                            {
                                { 0x0b, 2, T::Unsigned, "CROWDING", "crowding" },
                            },
                            {
                                { 0x00, 1, T::Unsigned, "LOW-TEMP", "lowest temperature" },
                                { 0x01, 1, T::Unsigned, "HI-TEMP", "highest temperature" },
                                { 0x02, 2, T::Signed, "%LIFE", "life" },
                                { 0x04, 3, T::Token, "NAME", "name (token)" },
                                { 0x07, 8, T::Bytes, "NICHES", "niches" },
                                { 0x0f, 1, T::Unsigned, "CARPETS / #PLANTS", "" },
                                { 0x10, 1, T::Unsigned, "PRODUCERS / #ANIMALS", "" },
                                { 0x11, 1, T::Unsigned, "HERBIVORES / TPLANTS", "" },
                                { 0x12, 1, T::Unsigned, "CARNIVORES / TANIMALS", "" },
                                { 0x13, 8, T::Bytes, "NCOUNT", "count per niche" },
                                { 0x1b, 1, T::Unsigned, "#SPECIES", "number of species" },
                            } });

        layouts.push_back({ 0x44,
                            "A lifeform on a planet (instance) and a lifeform species (record). Tokens point at "
                            "words in the game's vocabulary.",
                            "species record", true,
                            {
                                Qty(),
                                InstX(),
                                InstY(),
                                { 0x11, 1, T::Unsigned, "HITS", "hit points left" },
                                { 0x12, 1, T::Unsigned, "STUNS", "stun level" },
                                { 0x13, 1, T::Unsigned, "", "behaviour state" },
                                { 0x15, 1, T::Unsigned, "", "behaviour state" },
                                { 0x17, 1, T::Unsigned, "", "not read by the game" },
                                { 0x18, 3, T::Bytes, "", "behaviour state" },
                                { 0x1b, 1, T::Unsigned, "BEHAVE", "behaviour" },
                            },
                            {
                                { 0x00, 2, T::Unsigned, "CLLO", "first record of this species' class" },
                                { 0x02, 2, T::Unsigned, "CLHI", "last record of this species' class" },
                                { 0x04, 3, T::Token, "SHAPE", "shape" },
                                { 0x07, 3, T::Token, "EXTERIOR", "exterior" },
                                { 0x0a, 1, T::Unsigned, "REGION", "region record" },
                                { 0x0b, 1, T::Unsigned, "SIZE.INDEX", "size index" },
                                { 0x0c, 1, T::Unsigned, "NICHE", "niche" },
                                { 0x0d, 3, T::Token, "REDDEST", "reddest colour" },
                                { 0x10, 3, T::Token, "BLUEST", "bluest colour" },
                                { 0x13, 3, T::Token, "TEXTURE", "texture" },
                                { 0x16, 3, T::Token, "W.APPEND", "W appendage" },
                                { 0x19, 1, T::Unsigned, "W#", "number of W appendages" },
                                { 0x1a, 3, T::Token, "D.APPEND", "D appendage" },
                                { 0x1d, 1, T::Unsigned, "D#", "number of D appendages" },
                                { 0x1e, 3, T::Token, "A.APPEND", "A appendage" },
                                { 0x21, 1, T::Unsigned, "A#", "number of A appendages" },
                                { 0x22, 3, T::Token, "G.APPEND", "G appendage" },
                                { 0x25, 1, T::Unsigned, "G#", "number of G appendages" },
                                { 0x26, 3, T::Token, "G.MOBILITY", "ground mobility" },
                                { 0x29, 3, T::Token, "A.MOBILITY", "air mobility" },
                                { 0x2c, 2, T::Unsigned, "ORLO", "first record of this species' order" },
                                { 0x2e, 2, T::Unsigned, "ORHI", "last record of this species' order" },
                                { 0x30, 1, T::Unsigned, "SLOWEST", "slowest speed" },
                                { 0x31, 1, T::Unsigned, "FASTEST", "fastest speed" },
                                { 0x32, 1, T::Unsigned, "COLOR#", "colour" },
                                { 0x33, 1, T::Unsigned, "STUN.EFFECT", "stun effect" },
                                { 0x34, 1, T::Unsigned, "HIT.POINTS", "hit points" },
                                { 0x35, 1, T::Unsigned, "T.LEVEL", "temperament" },
                                { 0x36, 1, T::Unsigned, "I.LEVEL", "intelligence" },
                                { 0x37, 1, T::Unsigned, "A.LEVEL", "aggression" },
                                { 0x38, 2, T::Unsigned, "HEIGHT", "height" },
                                { 0x3a, 2, T::Unsigned, "VOLUME", "volume" },
                                { 0x3c, 2, T::Unsigned, "PROPORTION", "proportion" },
                                { 0x3f, 3, T::Token, "D.HUE", "" },
                                { 0x42, 3, T::Token, "D.TINT", "" },
                                { 0x45, 3, T::Token, "D.LUMENS", "" },
                                { 0x48, 3, T::Token, "D.STRUC", "" },
                                { 0x4b, 3, T::Token, "D.PROPOR", "" },
                                { 0x4e, 3, T::Token, "D.SIZE", "" },
                                { 0x51, 3, T::Token, "W.HUE", "" },
                                { 0x54, 3, T::Token, "W.TINT", "" },
                                { 0x57, 3, T::Token, "W.LUMENS", "" },
                                { 0x5a, 3, T::Token, "W.STRUC", "" },
                                { 0x5d, 3, T::Token, "W.PROPOR", "" },
                                { 0x60, 3, T::Token, "W.SIZE", "" },
                                { 0x63, 3, T::Token, "A.HUE", "" },
                                { 0x66, 3, T::Token, "A.TINT", "" },
                                { 0x69, 3, T::Token, "A.LUMENS", "" },
                                { 0x6c, 3, T::Token, "A.STRUC", "" },
                                { 0x6f, 3, T::Token, "A.PROPOR", "" },
                                { 0x72, 3, T::Token, "A.SIZE", "" },
                                { 0x75, 3, T::Token, "G.HUE", "" },
                                { 0x78, 3, T::Token, "G.TINT", "" },
                                { 0x7b, 3, T::Token, "G.LUMENS", "" },
                                { 0x7e, 3, T::Token, "G.STRUC", "" },
                                { 0x81, 3, T::Token, "G.PROPOR", "" },
                                { 0x84, 3, T::Token, "G.SIZE", "" },
                                { 0x87, 3, T::Token, "S.HUE", "surface hue" },
                                { 0x8a, 3, T::Token, "S.TINT", "surface tint" },
                                { 0x8d, 3, T::Token, "S.LUMENS", "surface lumens" },
                                { 0x90, 2, T::Unsigned, "ICON", "map icon" },
                                { 0x92, 3, T::Token, "RESEMBLES", "what it resembles" },
                                { 0x95, 3, T::Token, "SIZE", "size" },
                                { 0x9a, 1, T::Unsigned, "BIOD", "bio density" },
                                { 0x9b, 1, T::Unsigned, "", "read by the game; meaning not traced yet" },
                            } });

        layouts.push_back({ 0x82, "Chemical compounds.", "", false, {},
                            {
                                { 0x00, 3, T::Token, "name", "name (token)" },
                            } });

        layouts.push_back({ 0x87, "Average build of each crew race, for the personnel screen.", "", false, {},
                            {
                                { 0x00, 9, T::Text, "TYPE", "type" },
                                { 0x09, 1, T::Unsigned, "AVG. HT.", "average height, tenths of a meter" },
                                { 0x0a, 1, T::Unsigned, "AVG. WT.", "average weight" },
                            } });

        return layouts;
    }

    uint32_t ReadLE(const uint8_t* bytes, int size)
    {
        uint32_t value = 0;
        for (int i = size - 1; i >= 0; --i)
            value = (value << 8) | bytes[i];
        return value;
    }

    std::string Trimmed(const uint8_t* bytes, int size)
    {
        std::string text;
        for (int i = 0; i < size; ++i)
        {
            const uint8_t c = bytes[i];
            text += (c >= 0x20 && c < 0x7f) ? static_cast<char>(c) : '?';
        }
        while (!text.empty() && (text.back() == ' ' || text.back() == '.'))
            text.pop_back();
        return text;
    }

    std::string Hex(const uint8_t* bytes, int size)
    {
        std::string text;
        char buf[4];
        for (int i = 0; i < size; ++i)
        {
            std::snprintf(buf, sizeof(buf), i ? " %02X" : "%02X", bytes[i]);
            text += buf;
        }
        return text;
    }
}

const std::vector<ClassLayout>& AllClassLayouts()
{
    static const std::vector<ClassLayout> layouts = BuildLayouts();
    return layouts;
}

const ClassLayout* FindClassLayout(int classId)
{
    for (const ClassLayout& layout : AllClassLayouts())
    {
        if (layout.classId == classId)
            return &layout;
    }
    return nullptr;
}

std::vector<FieldDef> CoverRange(const std::vector<FieldDef>& fields, int begin, int end)
{
    std::vector<FieldDef> sorted = fields;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const FieldDef& a, const FieldDef& b) { return a.offset < b.offset; });

    std::vector<FieldDef> covered;
    int at = begin;
    for (const FieldDef& field : sorted)
    {
        if (field.offset < at || field.offset + field.size > end)
            continue;
        if (field.offset > at)
            covered.push_back({ at, field.offset - at, FieldType::Bytes, "", "unknown" });
        covered.push_back(field);
        at = field.offset + field.size;
    }
    if (at < end)
        covered.push_back({ at, end - at, FieldType::Bytes, "", "unknown" });
    return covered;
}

std::vector<FieldDef> InstanceFieldsFor(const DataArchive& data, const InstanceNode& node)
{
    if (node.classId == kClassString)
        return {};

    const int end = data.InstanceSize(node);
    const ClassLayout* layout = FindClassLayout(node.classId);
    if (!layout)
        return CoverRange({}, kInstanceHeaderSize, end);

    // Some classes keep data in the species byte; start there if they do.
    int begin = kInstanceHeaderSize;
    for (const FieldDef& field : layout->instanceFields)
        begin = std::min(begin, field.offset);
    return CoverRange(layout->instanceFields, begin, end);
}

std::vector<FieldDef> RecordFieldsFor(const DataArchive& data, int classId)
{
    const int size = data.RecordSize(classId);
    const ClassLayout* layout = FindClassLayout(classId);
    return CoverRange(layout ? layout->recordFields : std::vector<FieldDef>{}, 0, size);
}

std::string RecordName(const DataArchive& data, int classId, int record)
{
    const ClassLayout* layout = FindClassLayout(classId);
    const uint8_t* bytes = data.RecordBytes(classId, record);
    if (!layout || !bytes)
        return "";
    for (const FieldDef& field : layout->recordFields)
    {
        if (field.type == FieldType::Text)
            return Trimmed(bytes + field.offset, field.size);
        if (field.type == FieldType::CountedText)
            return Trimmed(bytes + field.offset + 1, std::min<int>(bytes[field.offset], field.size - 1));
    }
    return "";
}

std::string FormatField(const DataArchive& data, const FieldDef& field, const uint8_t* bytes)
{
    char buf[64];
    switch (field.type)
    {
    case FieldType::Unsigned:
        std::snprintf(buf, sizeof(buf), "%u", ReadLE(bytes, field.size));
        return buf;
    case FieldType::Signed:
    {
        const uint32_t raw = ReadLE(bytes, field.size);
        const int value = field.size == 1 ? static_cast<int8_t>(raw) : static_cast<int16_t>(raw);
        std::snprintf(buf, sizeof(buf), "%d", value);
        return buf;
    }
    case FieldType::Mask:
        std::snprintf(buf, sizeof(buf), field.size == 1 ? "0x%02X" : "0x%04X", ReadLE(bytes, field.size));
        return buf;
    case FieldType::Double:
    {
        const uint32_t high = ReadLE(bytes, 2);
        const uint32_t low = ReadLE(bytes + 2, 2);
        std::snprintf(buf, sizeof(buf), "%d", static_cast<int32_t>((high << 16) | low));
        return buf;
    }
    case FieldType::Link:
    {
        const int offset = static_cast<int>(ReadLE(bytes, 3));
        const int index = data.InstanceIndex(offset);
        if (index >= 0)
        {
            const InstanceNode& target = data.Instances()[static_cast<size_t>(index)];
            std::snprintf(buf, sizeof(buf), "0x%05X %s", offset, data.ClassName(target.classId).c_str());
            return buf;
        }
        std::snprintf(buf, sizeof(buf), "0x%05X", offset);
        return buf;
    }
    case FieldType::Text:
        return "\"" + Trimmed(bytes, field.size) + "\"";
    case FieldType::CountedText:
        return "\"" + Trimmed(bytes + 1, std::min<int>(bytes[0], field.size - 1)) + "\"";
    case FieldType::Token:
        std::snprintf(buf, sizeof(buf), "token 0x%06X", ReadLE(bytes, 3));
        return buf;
    case FieldType::RecordRef:
    {
        const int record = static_cast<int>(ReadLE(bytes, field.size));
        const std::string name = record < data.RecordCount(field.targetClass)
            ? RecordName(data, field.targetClass, record) : std::string();
        std::snprintf(buf, sizeof(buf), "%d", record);
        return name.empty() ? std::string(buf) : std::string(buf) + " (" + name + ")";
    }
    case FieldType::Enum:
    {
        const int value = static_cast<int>(ReadLE(bytes, field.size));
        std::snprintf(buf, sizeof(buf), "%d", value);
        const int slot = field.enumDef ? value - field.enumDef->first : -1;
        if (slot >= 0 && slot < static_cast<int>(field.enumDef->names.size()))
            return std::string(buf) + " (" + field.enumDef->names[static_cast<size_t>(slot)] + ")";
        return buf;
    }
    case FieldType::Bytes:
        return Hex(bytes, field.size);
    }
    return "";
}

} // namespace Starflight
