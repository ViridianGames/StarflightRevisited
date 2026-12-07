# Starflight Revisited

A port and remaster of Binary Systems' **Starflight** (1986, DOS), built on the Geist engine (C++17, raylib).

## Goals

1. **Faithful first.** Rebuild the game so it plays like the original: same galaxy, planets, crew, ship systems, aliens, conversations, combat, plot and timing.
2. **Remaster second.** Once a system matches the original, a remastered presentation (higher resolution, new art, modern UI) can sit beside the classic one, with a toggle between them. Game logic stays separate from drawing so both can share it.

## Ground rules

- **The player supplies the original game files.** Nothing from Starflight ships with the project. The data lives in `Redist/Data/starflight`:
  - `STARFLT.COM`: the Forth core (the 54,183-byte build);
  - `STARA.COM`: the data and the overlay modules;
  - `STARB.COM`: the world object tree, which is also the save game.
- **All code is our own.** Sebastian Macke's [starflight-reverse](https://github.com/s-macke/starflight-reverse) is the main reference for data formats, addresses and what each original routine does. It has no license, so it is read and understood, not copied. travisg's MIT-licensed [starflight](https://github.com/travisg/starflight) emulator runs the original and is used to compare behavior.
- **Verify against the original.** Each decoder and system is checked against the original's output, as `dump_planets` does for the planet catalog and terrain.

## Architecture

- **Data layer.** It reads everything in STARA/STARB, starting with the INSTANCE object tree. The original keeps the whole world there, including the player's progress, and saving means writing the tree back. The live world model mirrors that tree.
- **Game modes.** Each mode is a Geist state, matching the original's modules.
- **Presentation.** Classic mode draws at the original resolution in the 16-color EGA palette, scaled by whole multiples. A remastered presentation comes later.

## Build order

1. **Data layer and viewers:**
   - the full object tree;
   - text and messages;
   - pictures (ships, aliens, the starport) and fonts;
   - save and load.
2. **Starport:** crew personnel and training, ship configuration, the trade depot, the bank, operations and launch.
3. **Space flight:** the solar system, hyperspace and the galaxy map, fuel and time, nebulae and flux.
4. **Orbit and planets:** the orbital globe, landing, the terrain vehicle, minerals, life forms, scanning and cargo.
5. **Crew roles:** science and sensors, analysis, engineering, medical, navigation and the captain's log.
6. **Encounters:** alien ships, postures, communication and species behavior.
7. **Combat:** weapons, shields and damage.
8. **Story and events:** the flare, Endurium, the Crystal Planet, the Ancients and the ending.
9. **Remaster pass.**

## Current state

- **`StarflightData`:** reads the STARA/STARB directory, the instance tree, the planet types, the Earth map and the color maps. Its catalog of 270 star systems and 811 planets matches the original.
- **`PlanetGenerator`:** ports the original's MERCATOR-GEN terrain fractal and produces the same 48×24 maps from the same seeds.
- **`PlanetScanState`:** browses the planets and shows their surface scans.
- **`dump_planets`:** a command-line tool that checks the catalog and terrain.

See `Source/STARFLIGHT_DATA.md` for the data format notes.
