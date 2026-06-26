# Changelog

All notable changes to MLB Scores are recorded here. The version number lives in
`package.json` (`version`) and is read into the built `.pbw`; the store-facing
release notes below are pasted into the **Release notes** field on the
[Rebble Developer Portal](https://dev-portal.rebble.io/) when adding each release.

## 1.1.0 — Now on every Pebble

MLB Scores now runs across the whole Pebble lineup, not just Pebble Time 2:

- Added support for **OG Pebble** (aplite), **Pebble Time** (basalt), **Pebble 2**
  (diorite), and **Pebble Time Round** (chalk), alongside **Pebble Time 2** (emery).
- Black & white watches (OG Pebble, Pebble 2) get a clean, legible
  abbreviation-based layout, with colors mapped for two-tone displays.
- Round display (Pebble Time Round): centered game list and re-tuned spacing so
  logos, scores, and text are no longer clipped by the curved edge.
- Layout adapts automatically to every screen width (144 / 180 / 200 px).
- Memory-tuned for the OG Pebble's tight ~24 KB RAM budget.

## 1.0.0 — Initial release

- "Game Day" watchapp for Pebble Time 2 (emery): today's games list, live game
  detail (score, inning/outs, bases, count, batter/pitcher), and a scrollable
  scoring-moments feed.
- Live auto-refresh while a game is open; Clay settings for favorite team,
  refresh cadence, and an optional time bar.
