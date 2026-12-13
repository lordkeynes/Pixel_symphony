# Pixel Symphony

A concert hall, with **a symphony every hour**.

You look from the back of the stalls. The arched window and the organ are behind the clock, the
orchestra sits on its risers, the conductor stands on the podium, and three rows of audience are
in front of you. Each hour is one piece, compressed. The music runs `:00`–`:49`. Then the
interval and tuning count down to whatever plays at the top of the next hour.

It's part of the same family as Pixel Mission Control: the same chrome, the same 3x5 font at
reading size, the same LECO clock and the same weather script.

Emery only (200x228).

## Build

    npm install
    pebble build
    pebble install --emulator emery

`src/c/tables.h` and `resources/data/repertoire.bin` are **generated**.
`mockups/index.html` is the source of truth. The repertoire, who sits on stage for each piece,
the season decks, the holidays, the premiere dates and the font all live in its script:

    node tools/gen_tables.js             # after ANY change to mockups/index.html

Open `mockups/index.html` in a browser for the full mock-up. It has a time scrubber, a date
picker, the day's programme hour by hour, and a picker for any piece.

## Store assets

`publish/LISTING.md` is the listing copy. `publish/scenes.json` lists the store shots as times,
with fake weather. Pebble_tools makes all of it in one run (screenshots, icons and banner):

    python3 ../pebble_tools/store.py .

## Checking it against the mock-up

`scene.h`, `schedule.c` and `render.c` don't call the Pebble SDK, so they also build on a
desktop (`tests/host.c`):

    sh tests/run.sh

That runs two checks:

- **`tests/compare.js`** renders 22 scenes in the mock-up (headless Chromium) and in the C build,
  and counts the pixels that differ. The scenes include every holiday, the interval, tuning, the
  Farewell, a storm, fireworks and dawn. **It is 0 for all of them.** The C code works in doubles
  in the same order as the JavaScript. It rounds the way `Math.round` does. It uses the mock-up's
  integer hash instead of a float noise function. Anything that depends only on x (the arch, the
  hills, the lamp pools) is baked by the generator. So the watch draws the mock-up, pixel for
  pixel.
- **`tests/compare_plan.js`** checks the schedule against the mock-up's `plan()` for every hour of
  800 days. That covers two full years of holiday windows, anniversaries and deck wrap-arounds.
  **It is 0 differences.**

Both need Playwright. `pngjs` is optional: with it installed, `compare.js` also writes
mock-up | C | diff images to `build/compare/`.

## The hour

    :00-:49  the piece, its movements scaled onto the 50 minutes
    :50-:57  INTERVAL, the stage set with chairs for the next piece
    :58-:59  TUNING A440
             the panel counts down to the next piece, by the second (Clay toggle)

The panel at the bottom is Mission Control's event strip. It shows:

- the piece's name, at the longest size that fits;
- its clock, scaled onto the real duration;
- the movement, numbered in Roman numerals for symphonies and concertos;
- a progress rule with a tick at each movement boundary.

A white square beside the clock marks a holiday concert or a premiere anniversary.

## The programme

- **Anniversaries** come first. On the date a piece was premiered, it plays at the hour it was
  premiered (215 dates).
- **Holidays** come next:
  - **Every holiday:** the hall is dressed for the whole window, with a holiday concert at 19:00.
  - **On the day itself:** the concert also plays at 12:00 and 16:00, and the holiday's own
    symphony plays at 20:00.
  - **New Year's Eve:** concerts at 19:00, 21:00 and 23:00, so the 23:50 countdown runs to
    midnight. Beethoven 9 plays at 00:00.
- **Haydn's "Farewell"** plays at 23:00 every night. In the last movement the players leave one at
  a time until two violins are left.
- **Every other hour** is dealt from two decks that run on across days. Two hours in three come
  from the season's list, and the third comes from the rest of the repertoire. Each deck keeps
  one shuffled order for the year and is dealt round and round, so a piece waits a whole lap
  before it comes back.

There are 329 works:

- the symphonic canon from Haydn to Adams;
- concertos, with the soloist at the front;
- works for strings alone and for winds alone;
- choral symphonies;
- the holiday concerts.

**The stage holds only the players the score calls for.** A string serenade has strings and no
conductor's winds. Gran Partita has thirteen winds and a double bass. Choral movements add the
choir, and the soloists stand to sing. Bruckner and the Alpine Symphony bring Wagner tubas. The
biggest scores get three percussionists.

## What's on the watch, beyond the mock-up

- **Settings** (Clay):
  - Season: follow the calendar, or keep one season all year.
  - Holiday concerts on or off. Anniversaries play either way.
  - Live countdown.
  - Play on a flick of the wrist.
  - The family's units, location and display toggles.
- **A flick of the wrist** makes the orchestra play for eight seconds at 10 fps: bows, beats and
  the conductor's pattern (in three for waltzes, minuets and scherzos). A frame renders in about
  15 ms in the emulator. Otherwise the face redraws once a minute, and once a second only during
  the countdown.
- **Sunrise and sunset** come from the phone, through the family's Open-Meteo script, and set day,
  dusk and night in the window. Until the phone answers, the face uses the mock-up's 40°N
  approximation.
- **Memory:** about 51 KB of RAM of the 128 KB available. The repertoire stays in a resource and
  is read one piece at a time.

## Still open

- **The data is only partly checked.** A review corrected two premiere dates (Ives 4 on 29 January
  1927, Szymanowski 3 on 24 November 1921) and gave the Symphony of Psalms its harp. The rest of
  the premiere dates and line-ups are still from memory; check them before a store release. Bundled
  "and" titles (e.g. Don Juan and Till Eulenspiegel) carry the premiere date of the first-named work.
- **Only Emery is supported.** The hall uses every row of the 228.
- **No hardware run yet.** It has only run in the emulator; timings on a real watch are still to
  measure.
