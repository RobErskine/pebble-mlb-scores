# MLB Scores

A "Game Day" watchapp for the **Pebble Time 2 (emery)** that tracks live MLB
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

## Local development

### Prerequisites

- The [Pebble SDK](https://help.rebble.io/sdk/) with the **emery** platform
  installed (`pebble sdk install latest`).
- Python 3 with [Pillow](https://pillow.readthedocs.io/) (`pip install pillow`)
  — only needed if you want to regenerate icons or logos.

### Build & run in the emulator

```bash
cd mlb-scores
pebble build
pebble install --emulator emery
pebble screenshot --no-open --emulator emery shot.png
pebble logs --emulator emery
```

> **Note:** after editing `pebble.messageKeys` in `package.json`, run
> `pebble clean && pebble build` — waf doesn't track `package.json`, so the
> generated `message_keys.auto.h` otherwise goes stale.

### Run on a physical watch

1. Enable **Developer Mode** in the Pebble/Rebble phone app and note its IP.
2. With the phone app open and the watch connected:

```bash
pebble install --phone <phone-ip>
```

The pkjs networking runs inside the phone app, so the watch gets real live data
with no extra setup.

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
