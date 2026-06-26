# MLB Scores

A "Game Day" watchapp for **all Pebble devices** that tracks live MLB
baseball from your wrist. Browse today's schedule with scores and game state,
then drill into any game for live inning-by-inning detail — score, bases, count,
batter/pitcher, and a scrollable history of scoring moments. Live games refresh
automatically while you watch.

---

## Screenshots

<table>
  <tr>
    <td align="center"><img src="screenshot-list.png" width="200" alt="Today's games list"></td>
    <td align="center"><img src="screenshot-game.png" width="200" alt="Live game detail"></td>
    <td align="center"><img src="screenshot-final.png" width="200" alt="Final game with scoring moments"></td>
  </tr>
  <tr>
    <td align="center"><b>Today's games</b><br>logos, scores &amp; state</td>
    <td align="center"><b>Live detail</b><br>bases, count, batter/pitcher</td>
    <td align="center"><b>Scoring moments</b><br>full play-by-play history</td>
  </tr>
</table>

### On other Pebble watches

The same app runs across the whole Pebble lineup — adapting to each screen's size,
shape, and color depth (logos on color watches, abbreviations-only on black &amp; white).

<table>
  <tr>
    <td align="center"><img src="shot-aplite.png" width="180" alt="MLB Scores on OG Pebble (aplite)"></td>
    <td align="center"><img src="shot-basalt.png" width="180" alt="MLB Scores on Pebble Time (basalt)"></td>
    <td align="center"><img src="shot-diorite.png" width="180" alt="MLB Scores on Pebble 2 (diorite)"></td>
    <td align="center"><img src="shot-chalk.png" width="180" alt="MLB Scores on Pebble Time Round (chalk)"></td>
  </tr>
  <tr>
    <td align="center"><b>OG Pebble</b><br>144×168 · B&amp;W</td>
    <td align="center"><b>Pebble Time</b><br>144×168 · color</td>
    <td align="center"><b>Pebble 2</b><br>144×168 · B&amp;W</td>
    <td align="center"><b>Pebble Time Round</b><br>180×180 · round</td>
  </tr>
</table>

## Features

- **Today's games** — a scrollable list (~3 per screen) with team logos,
  abbreviations, scores, and game state ("Top 7", "Final", "7:05p").
- **Game detail** — fixed header (logos, big score, inning/outs, bases diamond,
  ball-strike count, batter/pitcher) plus a scrollable **Scoring Moments** feed.
- **Live auto-refresh** — while a game is live and open, the phone re-polls and
  re-renders it automatically; refresh stops once the game is Final.
- **Show Time** — optional thin bar at the top of the game screen showing the
  watch's current time.
- **Settings (Clay)** — pick a favorite team (pinned to the top of the list),
  set the live-refresh cadence (10/15/30/60s), and toggle Show Time.

---

## Architecture: phone is the brain, watch is a thin client

Pebble C cannot make HTTPS requests or parse JSON, so **all networking and
parsing happens on the phone** in PebbleKit JS. The watch only renders compact
delimited strings it receives over AppMessage, and sends back tiny request
messages.

```
┌─────────────┐   REQUEST_LIST / REQUEST_DETAIL(pk)   ┌──────────────┐   HTTPS   ┌────────────────┐
│  Watch (C)  │ ────────────────────────────────────▶ │ Phone (pkjs) │ ────────▶ │ statsapi.mlb.com│
│  thin UI    │ ◀──────────────────────────────────── │  the "brain" │ ◀──────── │  MLB Stats API  │
└─────────────┘   STATUS / LIST / DETAIL / PLAYS       └──────────────┘           └────────────────┘
                                                              ▲
                                              Clay config (favorite team,
                                              refresh cadence, show time)
```

- **Watch → Phone:** `REQUEST_LIST` (uint8) and `REQUEST_DETAIL` (uint32 gamePk).
- **Phone → Watch:** `STATUS` (loading/empty/error), `LIST`, `DETAIL`, `PLAYS`,
  and `SHOW_TIME`. Each payload is a single newline/pipe-delimited string.
- The phone self-polls with a `setTimeout` loop: fast cadence (the refresh
  setting) while a live game is on screen, otherwise idle (10 min).

### Why these data sources

- **Scores & state** come from the MLB Stats API:
  - List: `https://statsapi.mlb.com/api/v1/schedule?sportId=1&hydrate=linescore`
  - Detail: `https://statsapi.mlb.com/api/v1.1/game/{gamePk}/feed/live`
- **Team logos:** MLB only publishes SVG logos (which Pebble can't render), so
  `scripts/fetch_logos.py` pulls ESPN's raster PNGs, downscales them to 26px
  white chips, and writes one per team id under `resources/images/logos/`.

---

## Code structure

```
mlb-scores/
├── package.json            # app metadata, messageKeys, bundled resources
├── wscript                 # standard Pebble SDK waf build script
├── src/
│   ├── c/
│   │   ├── main.c          # the entire watch app (list + detail windows)
│   │   └── teams.h         # MLB team id → logo resource lookup table
│   └── pkjs/
│       ├── index.js        # the "brain": MLB API fetch, parse, poll, AppMessage
│       └── config.js       # Clay settings form (favorite team, refresh, show time)
├── resources/
│   └── images/
│       ├── menu_icon.png   # 25×25 launcher icon (baseball)
│       └── logos/<id>.png  # 30 team logo chips, named by MLB team id
└── scripts/
    ├── fetch_logos.py      # one-time: download + rasterize the 30 logos
    ├── make_icon.py        # generate the 25×25 launcher baseball icon
    └── make_store_icons.py # generate 80×80 + 144×144 store listing icons
```

### Watch side (`src/c/main.c`)

- **List window** — a native `MenuLayer`, one game per 74px row. `draw_team_line`
  renders each team's logo + abbreviation + score; SELECT drills into a game.
- **Detail window** — a full-window `ScrollLayer` wrapping a content `Layer`.
  `draw_header` paints the fixed header; `draw_moment` paints each scoring moment.
  `detail_layout` measures each moment's wrapped-text height so rows size
  themselves, and `detail_refresh_layout` re-runs layout whenever new data lands.
  An optional time bar (`time_bar_update_proc`) sits above the scroll layer; when
  enabled it insets the scroll layer so the content simply shifts down.
- **Parsing** — `get_field` / `field_int` split the pipe-delimited strings;
  `parse_list`, `parse_detail`, and `parse_plays` fill the in-memory models.
- **Persistence** — only the Show Time preference is persisted on the watch, so
  the bar renders immediately on launch before the phone pushes settings.

### Phone side (`src/pkjs/index.js`)

- `fetchSchedule()` builds the `LIST` payload and decides the poll cadence.
- `fetchDetail(pk)` builds the `DETAIL` + `PLAYS` payloads for the open game and
  drives its own refresh so live updates keep flowing (and stop at Final).
- `buildMoments()` assembles the scoring-moments feed (current inning's plays
  first for live games, then earlier scoring plays, then a "Game started" row).
- `config.js` defines the Clay form; settings are read with a `val()` unwrap
  helper. Favorite team and refresh cadence stay phone-side; Show Time is sent to
  the watch over AppMessage.

---

## Supported devices

| Platform | Watch model(s)            | Screen    | Color    |
|----------|---------------------------|-----------|----------|
| `aplite` | OG Pebble / Pebble Steel  | 144×168   | B&W      |
| `basalt` | Pebble Time / Time Steel  | 144×168   | 64-color |
| `chalk`  | Pebble Time Round         | 180×180 ⭕ | 64-color |
| `diorite`| Pebble 2                  | 144×168   | B&W      |
| `emery`  | Pebble Time 2             | 200×228   | 64-color |

> **Pebble 2 Duo (`flint`) and Pebble Round 2 (`gabbro`):** the app is
> architecturally ready for both. Add them to `targetPlatforms` in
> `package.json` once your installed SDK supports them, then rebuild.

Platform-specific behaviour:
- **B&W (aplite/diorite):** team logos are hidden (color chips would be
  invisible); team abbreviations shift left to fill the space. Accent colors
  map to white-on-black.
- **Round (chalk):** content is inset from the curved edges; the game list uses
  center-focused scroll.
- **aplite only:** game list capped at 12 games and scoring moments at 9 to fit
  the 24 KB RAM budget.

---

## Local development

### Prerequisites

- The [Pebble SDK](https://help.rebble.io/sdk/) with the target platforms
  installed (`pebble sdk install latest`).
- Python 3 with [Pillow](https://pillow.readthedocs.io/) (`pip install pillow`)
  — only needed if you want to regenerate icons or logos.

### Build & run in the emulator

```bash
cd mlb-scores
pebble clean && pebble build          # always clean after package.json changes
pebble install --emulator emery       # swap platform name as needed
pebble screenshot --no-open --emulator emery shot.png
pebble logs --emulator emery
```

> **Note:** after editing anything in `package.json` (platforms, messageKeys,
> resources), run `pebble clean && pebble build` — waf doesn't track
> `package.json`, so the generated `message_keys.auto.h` otherwise goes stale.

### Build & screenshot every platform at once

```bash
pebble clean && pebble build
for p in aplite basalt chalk diorite emery; do
  pebble install --emulator $p
  pebble screenshot --no-open --emulator $p shot-$p.png
done
pebble logs --emulator aplite   # watch for heap warnings on the 24 KB platform
```

### Run on a physical watch

1. Enable **Developer Mode** in the Pebble/Rebble phone app and note its IP.
2. With the phone app open and the watch connected:

```bash
pebble install --phone <phone-ip>
```

The pkjs networking runs inside the phone app, so the watch gets real live data
with no extra setup.

---

## Publishing / store listing

### Rebble app store

The [Rebble app store](https://apps.rebble.io/) is the primary distribution
channel for Pebble apps.

1. **Build the release PBW:**

   ```bash
   pebble clean && pebble build
   # The multi-platform bundle is at:
   ls build/mlb-scores.pbw
   ```

2. **Store screenshots:** the store accepts per-platform screenshots. Capture
   one list view and one detail view per platform using the emulator loop above.
   The 144×168 shots (aplite/basalt/diorite) can share a set; chalk needs its
   own 180×180 round crop; emery is 200×228.

3. **Platform compatibility declaration:** in the Rebble developer portal, set
   the **"Compatible hardware"** or **"Platforms"** field to all five platforms:
   `aplite`, `basalt`, `chalk`, `diorite`, `emery`. This makes the app
   installable from the store on every Pebble model.

4. **App metadata to update when releasing a new multi-platform version:**
   - Bump `"version"` in `package.json` (e.g. `"1.0.0"` → `"2.0.0"`)
   - Update the store description to list all supported devices
   - Upload the new `mlb-scores.pbw` to the developer portal
   - Add per-platform screenshots

### Adding `flint` / `gabbro` later

Once the Core Devices / Round-2 SDK is installed:

```bash
# 1. Add to package.json targetPlatforms:
#    "targetPlatforms": ["aplite","basalt","chalk","diorite","emery","flint","gabbro"]
#
# Also add "flint" and "gabbro" to targetPlatforms on the logo resources
# (already basalt/chalk/emery; add gabbro since it's color):
#    "targetPlatforms": ["basalt","chalk","emery","gabbro"]
#    (logos don't ship on flint — it's B&W)
#
# 2. Rebuild:
pebble clean && pebble build
#
# 3. Screenshot:
for p in flint gabbro; do
  pebble install --emulator $p
  pebble screenshot --no-open --emulator $p shot-$p.png
done
```

### Regenerate assets (optional)

```bash
python3 scripts/fetch_logos.py        # re-download + rasterize the 30 team logos
python3 scripts/make_icon.py          # regenerate the 25×25 launcher icon
python3 scripts/make_store_icons.py   # regenerate the 80×80 + 144×144 store icons
```

---

## Contributing

Contributions are welcome. A few guidelines to keep things consistent:

- **Match the existing style.** The watch code is plain C against the Pebble SDK;
  the phone code is ES5-flavored JavaScript (PebbleKit JS runs an old engine — no
  arrow functions, `let`/`const`, or template literals).
- **Keep the watch a thin client.** All networking, JSON parsing, and business
  logic belong in `src/pkjs/`. The watch should only render and request.
- **Mind the memory budget.** The emery heap is ~128KB. Load logo bitmaps only
  for visible rows and destroy them promptly.
- **Test before opening a PR.** Build cleanly, run in the emery emulator, and
  include a screenshot of any UI change. Note in the PR how you verified it.
- **Watch the AppMessage size.** The inbox is fixed; large payloads (e.g. the
  scoring-moments feed) must stay within the buffer.

Open an issue to discuss larger changes (new screens, round/gabbro support, etc.)
before building them out.

---

## Disclaimer

This app is an independent, unofficial project. It is **not affiliated with,
endorsed by, or sponsored by Major League Baseball, MLB Advanced Media, ESPN, or
any team or organization.** "MLB" and all team names, logos, and marks are the
property of their respective owners and are used here only to identify games for
informational purposes.

Game data is pulled from publicly accessible endpoints that may change or become
unavailable at any time, and may be delayed or inaccurate. This software is
provided **"as is", without warranty of any kind**. You use it **at your own
risk**. Do not rely on it for any official, wagering, or time-sensitive purpose.
