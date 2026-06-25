#!/usr/bin/env python3
"""Probe the MLB feed/live plays structure for a completed game so we can design
the Scoring Moments feature against the real data shape."""
import json
import urllib.request


def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=20) as r:
        return json.load(r)


sched = get("https://statsapi.mlb.com/api/v1/schedule?sportId=1")
games = []
for d in sched.get("dates", []):
    games += d.get("games", [])

final = next((g for g in games
             if g["status"]["abstractGameState"] == "Final"), games[0])
pk = final["gamePk"]
print("game", pk, final["teams"]["away"]["team"]["name"], "@",
      final["teams"]["home"]["team"]["name"], final["status"]["detailedState"])

feed = get("https://statsapi.mlb.com/api/v1.1/game/%d/feed/live" % pk)
plays = feed["liveData"]["plays"]
allp = plays.get("allPlays", [])
scoring = plays.get("scoringPlays", [])
print("allPlays:", len(allp), "scoringPlays idx count:", len(scoring))
print("has playsByInning:", "playsByInning" in plays)

print("\n--- sample scoring plays (about + result keys) ---")
for idx in scoring[:4]:
    p = allp[idx]
    a, r = p["about"], p["result"]
    print("inning %s %s | scoring=%s | %s-%s | rbi=%s | %s"
          % (a.get("halfInning"), a.get("inning"), a.get("isScoringPlay"),
             r.get("awayScore"), r.get("homeScore"), r.get("rbi"),
             r.get("description")))

print("\n--- last 3 plays overall (any) ---")
for p in allp[-3:]:
    a, r = p["about"], p["result"]
    print("inn %s %s out=%s | %s | %s"
          % (a.get("halfInning"), a.get("inning"), a.get("hasOut"),
             r.get("event"), (r.get("description") or "")[:70]))

# how the game-start time looks
gd = feed["gameData"]
print("\nstart:", gd["datetime"].get("dateTime"))
