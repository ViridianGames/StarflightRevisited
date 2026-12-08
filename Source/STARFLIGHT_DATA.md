# Starflight 1 data — STARA / STARB

## Source files

Place original Starflight 1 data here (copied from a GOG/DOS install):

```
Redist/Data/starflight/STARFLT.COM   (the 54,183-byte build)
Redist/Data/starflight/STARA.COM
Redist/Data/starflight/STARB.COM
```

`STARFLT.COM` is the Forth core. Its addresses match the starflight-reverse
analysis, and it is the build the travisg emulator accepts.

## What we parse

| Piece | Location | Notes |
|-------|----------|--------|
| Directory | STARA start, 21-byte entries | Offsets are paragraphs (`* 16`); addresses ≥ 256000 live in STARB |
| INSTANCE tree | STARB `@ 0x1006` | Circular sibling lists; class `0x17` = starsystem, `0x20` = planet |
| Class records | each class's DIRECTORY entry | Fixed-size records, packed per 1024-byte block (see below) |
| EARTH map | STARA EARTH resource | Fixed 48×24 map for species 18 (Sol III) |

## Object tree (INSTANCE)

Every record starts with an 11-byte header: next sibling, previous sibling and
first child (24-bit STARB offsets; siblings form a circular list), then the
class and species bytes. The class is the index of the class's DIRECTORY
entry, which also names it (0x17 STARSYSTEM, 0x1b MESSAGE, 0x30 STRING, ...).
That entry's `lsize` is the length of the class's data after the header.
STRING is the one variable-length class: its first data byte is its byte count.

`dump_instances` checks this: all 3,489 records fit end to end, no overlaps.

## Class records ("files")

A DIRECTORY entry gives a class's start, record count and record size. Its
records are packed into the data file's 1024-byte blocks and never cross a
block boundary: the first block holds as many records as fit before its end,
and each later block holds 1024 / size records from its start. The leftover
bytes are skipped. (The PLANET table's "14-byte gap" after record 34 is this
rule: its first block has room for 35 records and 14 spare bytes.)

An instance's species byte is usually its record number: an ELEMENT instance
is an amount of the element in ELEMENT record `species`, a VESSEL is a ship of
the design in VESSEL record `species`, and so on.

## Fields

`StarflightFields.cpp` lists the fields of every class that holds data, with
the instance fields (IFIELDs) and record fields (AFIELDs) kept apart.

- Offsets and sizes are the shipped game's own field definitions.
- Names are the original ones from the Binary Systems source listings
  (November 1985) where those match the shipped layout, or from the shipped
  game's dictionary. Where neither names a field, the name describes its use
  (lower case, e.g. `region seed`).
- Meanings come from the game code that reads or writes each field.
- Numbers are little-endian, except Forth doubles (bank amounts), which store
  the high 16-bit cell first.
- PLANET records only store bytes 0-9. The minerals, temperatures and
  atmosphere fields are filled in when the player arrives at a planet and are
  zero in the data files.
- Creature and region "tokens" are 3-byte pointers into the game's vocabulary;
  the word lists are not decoded yet.

Not decoded yet (`dump_instances --unknown` lists them, with how many records
hold data there):

| Class | Bytes | Notes |
|-------|-------|-------|
| BOX | 0x0B-0x10 | blank except in a few boxes |
| ORIGINATOR | 0x0E-0x11 | data in 10 of 15 races; no shipped code reads these bytes |
| MESSAGE | 0x13-0x14, 0x18-0x1B | blank fill so far |
| MESSAGE' | 0x0B-0x0C | an increasing number |
| ENCOUNTER | 0x0C, 0x1A | 0x1A is 0 or 1 |
| STAR | 0x0B-0x10 | one instance |
| CREATURE | instance 0x13-0x1A | behaviour state while on a planet |
| SHIP, VESSEL, ASSIGN-CREW | a few bytes each | blank in the stored data |


STRING records with species 0x20 hold compressed text: after the byte count
come the character count and then the encoded bits. Other STRING records are
plain text (in this data, only blank name buffers).

- Huffman code. The branch table is 100 bytes in STARFLT.COM at 0xBBB1. Each
  node is two bytes, one per bit; an entry below 0x80 is an ASCII character,
  otherwise move (entry & 0x7F) * 2 bytes further on from the current node.
- Bit order, as the original decoder reads it: bit 7 of the first byte, then
  for each later byte its bits 6..0 followed by its bit 7.
- A MESSAGE's text is the STRING its 24-bit field at byte 10 points to (that
  field overlaps the species byte). Each message's string is stored just
  before the message and is not part of the tree.

All 787 compressed strings in the tree decode to their stated length, and
match starflight-reverse's decoded output; the 39 message texts follow each
message's own link.

## Pictures, icons and fonts

`StarflightArt.cpp` decodes them; `dump_art` lists them and can write PPMs, and
the art browser (A on the title screen) shows them.

All art is in the game's 160 x 200 space, each pixel twice as wide as tall.
Colours are stored as CGA values; the game maps them to EGA through two
16-byte tables in STARFLT.COM (file offsets 0x4EBB and 0x4ECD, one entry per
named colour, BLACK to WHITE). Bitmaps are 16-bit little-endian words read
from bit 15 down, filling rows left to right with no padding between rows.

| Format | Files | Layout |
|--------|-------|--------|
| Layered picture | TPORT-PIC, BPORT-PIC, the ten `*-CPIC` aliens, COP-CPIC, MED-PIC | u16 total length, u8 height, u8 width, u8 layer count; each layer: u16 length (header included), u8 colour, u8 kind, then a run list (kind != 0) or a bitmap (kind 0) |
| Run list | HUM/VEL/THR/ELO/AND-PIC (54 x 100, GREY2); ship outlines in VES-BLT (41 x 55, GREY1) | u16 count, then run lengths: even runs paint, odd runs skip, wrapping at each row's end |
| Screen | SPLASH, CREDITS | 160 x 200, 4 bits a pixel, high nibble first, bottom row first |
| Frames | LSYSICON, MSYSICON, SSYSICON (stars on the galaxy map) | u8 height, u8 width, u8 frame count; each frame a colour byte and a bitmap |
| Map icon | ICON1:1, ICON1:2, ICON1:4 (one file per zoom) | 18-byte records: two layers of colour byte + 8 x 8 bitmap |
| Fonts | FONTS | font 1: 3 x 5 at 0 (2 bytes a character, ' ' to 'Z'), four 5 x 5 symbols at 0x76; font 2: 7 high at 0x86, 6 bytes a character, widths at 0x1E8; font 3: 9 high capitals at 0x223, 8 bytes a character, font 2's widths |

A VESSEL record's VES-BLT is the STARB offset of that ship's outline.

The starport is two pictures: TPORT-PIC on top, BPORT-PIC below it. The crew
and ship outlines paint the background, leaving the figure empty.

Not decoded yet: GALAXY and PHAZES (data tables, not pictures, as far as their
use shows), and any art kept inside overlay code.

## Planet seeds (same as original)

- Default: mercator seed = **instance offset** (low 16 bits).
- Species **≥ 18**: seed = **planet type `tseed`** from the PLANET table.
- Species **18 (Earth)**: heightmap is the EARTH resource (not fractal).

Catalog size on the GOG data set: **270 starsystems**, **811 planets**. Verified 1:1 against [s-macke/starflight-reverse](https://github.com/s-macke/starflight-reverse) `starsystem.h` planet entries.

## Terrain generation

`PlanetGenerator::GenerateMercator(seed)` ports **MERCATOR-GEN** from FRACT-OV:

- LCG: `seed = seed * 0x7ABD + 0x1B0F` (16-bit, signed IMUL, low word kept)
- Midpoint displacement on a **48×24** signed height field
- Scale `0x75`, ratio `0x5192 / 0x7FFF`, sphere wrap on
- Region `(0,0)–(48,23)`, four corner anchors from RRND

## Tools

```bash
# List catalog + optional PPM previews
./Redist/dump_planets Redist/Data/starflight
./Redist/dump_planets Redist/Data/starflight --ppm /tmp/maps --limit 20
```

PPMs show greyscale height on top and a simple land/sea false-color strip below.

## Code

- `Source/StarflightData.h/.cpp` — archive load, object tree, class records, text decoding, galaxy catalog
- `Source/StarflightFields.h/.cpp` — every class's fields, and formatting their values
- `Source/StarflightArt.h/.cpp` — pictures, icons and fonts
- `Source/ArtState.cpp` — art browser (A on the title screen)
- `Source/tools/dump_art.cpp` — lists the art; `--ppm <dir>` writes each picture as a PPM
- `Source/PlanetGenerator.h/.cpp` — mercator fractal
- `Source/tools/dump_planets.cpp` — CLI verification tool
- `Source/tools/dump_instances.cpp` — prints the object tree (`--tree`), all text (`--text`), every
  instance's fields (`--fields`), every class record (`--records`) and the bytes not decoded yet (`--unknown`)
- `Source/ObjectTreeState.cpp` — in-game object tree browser (O on the title screen)

## The starport's data

- **Instances.** New instances come from the INACTIVE list (at 0x1032 in STARB; a deleted instance's species is its data size) or from the free space whose next byte and end are the 24-bit words at STARB 0x1000 and 0x1003 (VANEWSPACE). An instance never crosses a 1024-byte block: the rest of a block becomes a STRING filler on the INACTIVE list.
- **BANK:** MASTERBALANCE (0x0b, the booked balance) and BALANCE (0x0f, the working balance), Forth doubles; TFLAG (0x13) marks a change to book. Each BANK-TRANS child holds T-AMT (0x0b, the booked balance minus the new one, so money in is negative) and T-DATE (0x0f); its species is the kind (the BANK-TRANS records: FINE, SHIP CONFIGURATION, TRADE DEPOT, BONUS, PERSONNEL, INTEREST, GAME PURCHASE). Nine are kept.
- **CREWMEMBER** (the 25 PERSONNEL children): name (counted, 0x0b), five skills (0x1a-0x1e), vitality (0x1f), status (0x20: bit 0 on file, bit 1 dead, bit 3 at a post), file number (0x22); the race is the species. CREWMEMBER records: race name, starting skills (0x08), maximum skills (0x0d), learning rate (0x12), durability (0x13). PSTATS records: type, average height and weight.
- **ASSIGN-CREW:** six 24-bit pointers at 0x11: captain, science officer, navigator, engineer, communications, doctor.
- **SHIP:** each part is a word, condition (low byte, %) and class (high byte, low three bits): armor 0x11, engine 0x13, sensors 0x15, communications 0x17, shields 0x19, missile launcher 0x1b, laser 0x1d; cargo pods 0x1f (a bit per pod, 16); acceleration 0x25; mass 0x27; shield points 0x30; armor points 0x32; name 0x34 (counted); free cargo space 0x43 (tenths of a cubic meter; a pod adds 50 m3).
- **Goods:** the ship's hold is SHIP's BOX of species 0x17, the depot's stock TRADE-DEPOT's BOX of species 0x16; inside, a BOX per kind (0x0a elements, 0x0f artifacts, 0x0e specimens). An ELEMENT's quantity (0x0b) is in tenths of a cubic meter; ELEM-VAL (record 0x10) is the price of a tenth. ARTIFACT records: name, analysis text (0x18, an ANALYZE-TEXT record of five 38-character lines), volume (0x19, tenths), value (0x1b), analysed flag (0x1d; the game sets it).
