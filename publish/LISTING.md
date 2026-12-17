# Pixel Symphony — App Store listing

Everything here is ready to upload. **Nothing has been published** — see
"How to publish" at the bottom; that step needs your login and your say-so.

## Facts

| Field | Value |
|---|---|
| Name | Pixel Symphony |
| Author | Keynes |
| Version | 1.0.0 |
| UUID | `037088f3-6940-40e0-bb63-959b6d9bda90` |
| Platforms | emery (Pebble Time 2 / Core Time 2, 200×228) |
| Type | Watchface |
| Capabilities | location, configurable |
| File | `build/pixel-symphony-1.0.0.pbw` |

## Suggested category

**Faces** — a concert hall with a symphony every hour.

## Short description

> A pixel-art concert hall, playing a different symphony at the top of every hour

## Long description

A pixel-art watchface of a concert hall, seen from the back of the stalls. The arched window
and the organ pipes are behind the clock, the orchestra sits on its risers, the conductor beats
time on the podium, and three rows of audience are in front of you.

Every hour is one piece, compressed. The music plays from the top of the hour to :49, the
movements scaled to fit. The bottom panel names the piece and the movement and keeps its clock.
Then the house lights come up for the interval and the oboe gives the A, and a countdown runs to
whatever plays next.

There are 329 works, from Haydn to John Adams: symphonies, concertos with the soloist at the
front, choral symphonies with the choir and soloists on stage, and works for strings or winds
alone. The stage holds only the players each score calls for. The programme follows the seasons,
and Haydn's "Farewell" Symphony plays every night at 11. In its last movement the players leave
one by one until two violins are left.

On the anniversary of a premiere, that piece plays at the hour it was first performed. The hall
dresses for the holidays and puts on holiday concerts: Christmas, New Year, the Fourth of July,
Halloween, Valentine's Day, St. Patrick's Day and more. Flick your wrist and the orchestra plays
for a few seconds.

## Assets

- `store/emery/` — emery captures: a symphony in progress, the interval,
  tuning, a holiday concert and a premiere
- `store/icon_48x48.png`, `icon_80x80.png`, `icon_144x144.png` — store icons,
  from the drawn 25×25 mark via the shared `tools/make_icons.py`
- `store/menu_icon_25x25.png` — the mark already embedded in the .pbw
- `store/banner_720x320.png` — wide listing banner

## Release notes

> **1.0.0** — First release, emery only. 329 works, 215 premiere anniversaries,
> holiday concerts, the Farewell at 23:00, and the flick-to-play animation.

## Before you publish

- **No hardware run yet.** It has only run in the emulator; measure the
  animation timings on a real watch first (a frame renders in about 15 ms in
  the emulator).
- `sh tests/run.sh` — both checks must stay at 0 differences.

## How to publish

Requires a browser sign-in, and it puts the watchface out publicly — so run it
yourself when you're ready:

```bash
npm install
node tools/gen_tables.js         # only if mockups/index.html changed
pebble build                     # build/pixel-symphony-1.0.0.pbw
sh tests/run.sh
pebble login                     # one-time, opens a browser
pebble publish                   # interactive: prompts for name, description, category, art
```
