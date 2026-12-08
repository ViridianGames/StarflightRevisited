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

## Saved games

The original saved over its own data files: one save, no loading while playing,
and a new game meant restoring the original disks. Here:

- **The original files are never written.** A new game is a copy of them.
- **Saves go in `Redist/Saves`**, as many as the player likes. Each holds the
  1024-byte blocks of STARA/STARB the game has changed (what the original wrote
  back) and the game's own variables (what the original kept in memory). See
  `Source/SaveGame.h` for the format.
- **ESC opens the game menu anywhere**, as in the original, with Save, Load,
  Resume and Quit. Saving doesn't end the game.
- **F5 quick saves, F9 quick loads.**
- **Optional autosave on takeoff and landing.**
- **A save only loads with the original files it was made from.**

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

- **`StarflightData`:** reads the STARA/STARB directory, the instance tree, the planet types, the Earth map, the color maps and the text table. Its catalog of 270 star systems and 811 planets matches the original.
- **`PlanetGenerator`:** ports the original's MERCATOR-GEN terrain fractal and produces the same 48×24 maps from the same seeds.
- **`PlanetScanState`:** browses the planets and shows their surface scans.
- **`dump_planets`:** a command-line tool that checks the catalog and terrain.
- **Object tree:** every INSTANCE record is read, with class names and record sizes taken from the game's own directory. `ObjectTreeState` browses it, and `dump_instances` prints it.
- **Text:** the game's compressed strings decode, using the branch table in the player's own STARFLT.COM. Messages show their text.
- **Art:** the pictures, icons and fonts in the data files decode (`StarflightArt`): title and credits screens, the starport, alien portraits, crew and ship outlines, star and map icons, and the game's three fonts. The art browser and `dump_art` show them.
- **Start-up:** title screen (the original's picture), then any key shows the Interstel police warning (its text read from the player's GAME-OV overlay, drawn in SoftSquare on the original's text-mode layout), then any key opens the main menu: New Game, Load Game, Options (autosave on or off, kept in `Redist/options.cfg`) and Quit. P, O and A on the title screen open the development tools.
- **Saved games:** `SaveGame` saves a game in progress to `Redist/Saves` and loads it back: new game, save to a slot, load, quick save and load, and autosave are in place (`GameGlobals`). In play, ESC opens the game menu (resume, save to a new or existing slot, load, options, quit to the main menu) and F5/F9 quick save and load (`GameMenu`). The takeoff and landing autosaves come with launch. `save_tool --selftest` checks a save round trip; `--info` shows what a save holds.
- **Starport:** New Game and Load Game go to the starport concourse (`StarportState`), a port of the original's PORTMENU overlay. The walker's frames, its walk steps, the floor's walls, the seven doors and their names, and the start position are all read from that overlay in the player's data, and the walking, wall and doorway rules follow the original. Standing in a doorway shows its name; Enter goes in. Every door works: the six rooms below, and the docking bay's pre-flight check. The walker's position is kept in the save.
- **Operations** (`OperationsState`, a port of OP-OV): the Interstel panel with its emblem, the NOTICES / EVALUATION / EXIT bar, notices typed into the window and scrolled as the original does (each notice appears once its stardate comes; up and down move between them; "no new notices" offers the last one again), and the evaluations of logged planets, with the supplemental ones (lost terrain vehicle, towing, mission complete). Every word and table comes from OP-OV in the player's data; the notices and evaluations come from the game's object tree. Fines are booked with the bank. Rooms draw on `PixelScreen`, the original's 160 x 200 screen with its own line, fill, XOR, text and block-copy operations.
- **Bank** (`BankState`, BANK-OV; the account rules in `Bank`): the last nine transactions and the balance. Purchases change the working balance; leaving a room books the change as one transaction (FINE, SHIP CONFIGURATION, TRADE DEPOT, PERSONNEL ...), as the original does. Interest (12% a year) is paid at takeoff.
- **Personnel** (`PersonnelState`, PERSONNEL-OV): the 25 crew files; create (race with its picture and statistics, then a typed name, refused if already on file), train a skill (300 MU a session, up to the race's maximum, androids excepted), delete.
- **Crew assignment** (`CrewAssignmentState`, ASSCREW-OV): a living crew member for each of the six posts, captain to doctor.
- **Trade depot** (`TradeDepotState`, TDEPOT-OV with IT-OV's item lists): buy elements (the hold's amount is shown, as in the original) and artifacts, sell cargo at half value (Endurium at full), analyse artifacts (500 MU the first time). Goods move between the depot's and the ship's hold boxes in the object tree.
- **Ship configuration** (`ShipConfigState`, CONFIG-OV and SHIPGRPH-OV): buy and sell cargo pods, engines, shields, armor, missile launchers and lasers by class (the price table is the overlay's), repair, christen the ship; the ship's picture shows what is fitted.
- **Docking bay** (`PreflightState`, CHKFLIGHT-OV): the pre-flight check sends the player to Operations, Crew Assignment, Ship Configuration or the Trade Depot as the original does; when nothing is missing the ship takes off (crew on file but not aboard regain vitality, the bank pays interest, the takeoff autosave is made). Space flight itself is next.
- **Object tree changes:** `DataArchive` creates, moves and deletes instances as the original does (`CreateInstance` uses the INACTIVE list and the VANEWSPACE allocator, never crossing a 1024-byte block), so purchases, crew and transactions live in the world data and in saves.
- **Game variables:** the original's own variables (STARDATE, ?TV and the rest) are read by name with `GameVariable()`; a new game starts them at the player's STARFLT.COM values, and the save keeps them.
- **Fields:** every class that holds data has its instance fields and record fields listed (`StarflightFields`), with original names where known. The viewer and `dump_instances` show them decoded. A few groups of bytes are still unknown; `STARFLIGHT_DATA.md` lists them.

See `Source/STARFLIGHT_DATA.md` for the data format notes.
