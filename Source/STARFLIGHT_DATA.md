# Starflight 1 data — STARA / STARB planets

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
| PLANET types | STARB PLANET table | 22-byte records; GOG builds insert **14 bytes of `0x20`** between types 34 and 35 |
| EARTH map | STARA EARTH resource | Fixed 48×24 map for species 18 (Sol III) |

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

- `Source/StarflightData.h/.cpp` — archive load + galaxy catalog
- `Source/PlanetGenerator.h/.cpp` — mercator fractal
- `Source/tools/dump_planets.cpp` — CLI verification tool
