// PebbleKit JS — the "brain". Pebble C can't do HTTPS/JSON, so all networking
// and parsing happens here. We fetch from the MLB Stats API, build compact
// pipe/newline-delimited strings, and ship them to the watch over AppMessage.
// The watch only renders strings and sends back small REQUEST_* messages.
var Clay = require('pebble-clay');
var clayConfig = require('./config');
var clay = new Clay(clayConfig, null, { autoHandleEvents: false });

// ---- Static team data (avoids an extra /teams API call) ----
// MLB Stats API team id -> display abbreviation.
var ABBR = {
  108: 'LAA', 109: 'ARI', 110: 'BAL', 111: 'BOS', 112: 'CHC', 113: 'CIN',
  114: 'CLE', 115: 'COL', 116: 'DET', 117: 'HOU', 118: 'KC', 119: 'LAD',
  120: 'WSH', 121: 'NYM', 133: 'OAK', 134: 'PIT', 135: 'SD', 136: 'SEA',
  137: 'SF', 138: 'STL', 139: 'TB', 140: 'TEX', 141: 'TOR', 142: 'MIN',
  143: 'PHI', 144: 'ATL', 145: 'CWS', 146: 'MIA', 147: 'NYY', 158: 'MIL',
};
function abbr(id) { return ABBR[id] || '?'; }

var SCHEDULE_URL = 'https://statsapi.mlb.com/api/v1/schedule?sportId=1&hydrate=linescore';
var FEED_URL = 'https://statsapi.mlb.com/api/v1.1/game/{pk}/feed/live';

// STATUS codes mirrored on the watch.
var ST_OK = 0, ST_LOADING = 1, ST_EMPTY = 2, ST_ERROR = 3;

var IDLE_MS = 10 * 60 * 1000;   // poll cadence when all games are preview/final
var refreshSecs = 15;           // live poll cadence (user setting: 10/15/30/60)

var favoriteId = 'none';        // from Clay
var showTime = false;           // from Clay; sent to watch over AppMessage
var openDetailPk = 0;           // != 0 while a detail window is open on the watch
var openDetailState = 0;        // 'P'/'L'/'F' of the open game; 0 = none
var lastAnyLive = false;        // last schedule view (for cadence decisions)
var pollTimer = null;
var watchPlatform = '';         // set at 'ready'; used to cap payloads on tight-RAM platforms

// ---- helpers ----

function val(v) {
  return (v && typeof v === 'object' && 'value' in v) ? v.value : v;
}

function loadSettings() {
  try {
    var s = clay.getSettings();  // persisted form values
    if (s && s.FAVORITE_TEAM != null) favoriteId = String(val(s.FAVORITE_TEAM));
    if (s && s.REFRESH_SECS != null) {
      var n = parseInt(val(s.REFRESH_SECS), 10);
      if (n >= 5) refreshSecs = n;
    }
    if (s && s.SHOW_TIME != null) showTime = !!val(s.SHOW_TIME);
  } catch (e) { /* no settings yet */ }
}

function clean(s) {
  // Strip delimiters from free text so the watch can split safely.
  return String(s == null ? '' : s).replace(/[|\n]/g, ' ');
}

function getJSON(url, onok, onerr) {
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.timeout = 12000;
  xhr.onload = function () {
    if (xhr.status >= 200 && xhr.status < 300) {
      try { onok(JSON.parse(xhr.responseText)); }
      catch (e) { onerr(e); }
    } else { onerr(new Error('HTTP ' + xhr.status)); }
  };
  xhr.onerror = function () { onerr(new Error('network')); };
  xhr.ontimeout = function () { onerr(new Error('timeout')); };
  xhr.send();
}

function stateChar(abstractState) {
  var s = String(abstractState || '');
  if (s.indexOf('Live') === 0) return 'L';
  if (s.indexOf('Final') === 0) return 'F';
  return 'P';  // Preview / scheduled
}

// Local start time for preview games, e.g. "7:05p".
function startTime(iso) {
  var d = new Date(iso);
  var h = d.getHours(), m = d.getMinutes();
  var ap = h < 12 ? 'a' : 'p';
  var hh = h % 12; if (hh === 0) hh = 12;
  return m ? (hh + ':' + (m < 10 ? '0' + m : m) + ap) : (hh + ap);
}

// Short half-inning string for the list/detail, e.g. "Top 7" / "Bot 3".
function inningStr(ls, sc, iso) {
  if (sc === 'F') {
    var inn = ls && ls.currentInning;
    return (inn && inn !== 9) ? ('F/' + inn) : 'Final';
  }
  if (sc === 'P') return startTime(iso);
  if (ls) {
    var top = (ls.inningState ? ls.inningState.indexOf('Top') === 0 : ls.isTopInning);
    return (top ? 'Top ' : 'Bot ') + (ls.currentInning || '');
  }
  return 'Live';
}

// ---- schedule (game list) ----

function fetchSchedule() {
  getJSON(SCHEDULE_URL, function (data) {
    var games = [];
    var dates = data.dates || [];
    for (var i = 0; i < dates.length; i++) {
      var gs = dates[i].games || [];
      for (var j = 0; j < gs.length; j++) games.push(gs[j]);
    }
    if (!games.length) {
      lastAnyLive = false;
      send({ STATUS: ST_EMPTY, LIST: '' });
      scheduleNextPoll();
      return;
    }

    var rank = { L: 0, P: 1, F: 2 };
    games.sort(function (a, b) {
      var fa = isFavorite(a) ? 0 : 1, fb = isFavorite(b) ? 0 : 1;
      if (fa !== fb) return fa - fb;
      var ra = rank[stateChar(a.status.abstractGameState)];
      var rb = rank[stateChar(b.status.abstractGameState)];
      if (ra !== rb) return ra - rb;
      return new Date(a.gameDate) - new Date(b.gameDate);
    });

    var anyLive = false;
    var rows = games.map(function (g) {
      var sc = stateChar(g.status.abstractGameState);
      if (sc === 'L') anyLive = true;
      var away = g.teams.away, home = g.teams.home;
      return [
        g.gamePk, away.team.id, home.team.id,
        abbr(away.team.id), abbr(home.team.id),
        (away.score == null ? '' : away.score),
        (home.score == null ? '' : home.score),
        sc, inningStr(g.linescore, sc, g.gameDate),
      ].join('|');
    });

    lastAnyLive = anyLive;
    // aplite has a 2 KB inbox; cap the game list to fit.
    var maxGames = (watchPlatform === 'aplite') ? 12 : 24;
    if (rows.length > maxGames) rows = rows.slice(0, maxGames);
    send({ STATUS: ST_OK, LIST: rows.join('\n') });
    scheduleNextPoll();
  }, function (err) {
    console.log('[mlb] schedule error: ' + err);
    send({ STATUS: ST_ERROR });
    lastAnyLive = false;
    scheduleNextPoll();
  });
}

function isFavorite(g) {
  if (favoriteId === 'none') return false;
  var f = parseInt(favoriteId, 10);
  return g.teams.away.team.id === f || g.teams.home.team.id === f;
}

// ---- game detail ----

function lastPlayText(plays) {
  if (!plays) return '';
  var cur = plays.currentPlay;
  if (cur && cur.result && cur.result.description) return cur.result.description;
  var all = plays.allPlays || [];
  for (var i = all.length - 1; i >= 0; i--) {
    if (all[i].result && all[i].result.description) return all[i].result.description;
  }
  return '';
}

// One "moment" row: "tag|desc|score|kind" (kind: S scoring, P play, G start).
function momentRow(p, kindHint) {
  var a = p.about || {}, r = p.result || {};
  var tag = (a.halfInning === 'top' ? 'Top ' : 'Bot ') + (a.inning || '');
  var desc = clean(r.description || r.event || '');
  var scoring = !!a.isScoringPlay;
  var score = scoring
    ? ((r.awayScore == null ? '' : r.awayScore) + '-' + (r.homeScore == null ? '' : r.homeScore))
    : '';
  return tag + '|' + desc + '|' + score + '|' + (scoring ? 'S' : kindHint);
}

// Build the scrollable history (newest first). Live games lead with the current
// inning's plays (scoring or not); then scoring plays from earlier innings; then
// a "Game started" row. Finished games are just scoring plays 9th->1st + start.
function buildMoments(live, gameData, sc, ls) {
  var plays = live.plays || {};
  var allp = plays.allPlays || [];
  var scoringIdx = plays.scoringPlays || [];
  var isLive = (sc === 'L');
  var curInning = ls.currentInning || 0;
  var rows = [];
  var seen = {};

  // aplite has a 2 KB inbox; leave room for the game-start row at the end.
  var maxMoments = (watchPlatform === 'aplite') ? 9 : 23;

  if (isLive && curInning) {
    for (var i = allp.length - 1; i >= 0; i--) {
      var p = allp[i];
      if (!p.about || p.about.inning !== curInning) break;  // current inning is a suffix
      if (!(p.result && (p.result.description || p.result.event))) continue;  // skip empty AB
      rows.push(momentRow(p, 'P'));
      seen[p.about.atBatIndex] = 1;
      if (rows.length >= maxMoments) break;
    }
  }

  for (var j = scoringIdx.length - 1; j >= 0 && rows.length < maxMoments; j--) {
    var sp = allp[scoringIdx[j]];
    if (!sp || !sp.about || seen[sp.about.atBatIndex]) continue;
    rows.push(momentRow(sp, 'S'));
  }

  var st = startTime((gameData.datetime && gameData.datetime.dateTime) || '');
  rows.push('|Game started|' + st + '|G');
  return rows.join('\n');
}

function fetchDetail(pk) {
  getJSON(FEED_URL.replace('{pk}', pk), function (data) {
    if (openDetailPk !== pk) return;  // user already left this game
    var live = data.liveData || {};
    var gameData = data.gameData || {};
    var ls = live.linescore || {};
    var off = ls.offense || {};
    var cur = (live.plays && live.plays.currentPlay) || {};
    var matchup = cur.matchup || {};
    var sc = stateChar(gameData.status && gameData.status.abstractGameState);
    openDetailState = sc;  // track so poll() can stop once Final

    var awayId = gameData.teams && gameData.teams.away ? gameData.teams.away.id : 0;
    var homeId = gameData.teams && gameData.teams.home ? gameData.teams.home.id : 0;
    var lsTeams = ls.teams || { away: {}, home: {} };

    var fields = [
      pk, awayId, homeId, abbr(awayId), abbr(homeId),
      (lsTeams.away.runs == null ? 0 : lsTeams.away.runs),
      (lsTeams.home.runs == null ? 0 : lsTeams.home.runs),
      inningStr(ls, sc, gameData.datetime && gameData.datetime.dateTime),
      (ls.outs == null ? 0 : ls.outs),
      (ls.balls == null ? 0 : ls.balls),
      (ls.strikes == null ? 0 : ls.strikes),
      off.first ? 1 : 0, off.second ? 1 : 0, off.third ? 1 : 0,
      clean(matchup.batter && matchup.batter.fullName),
      clean(matchup.pitcher && matchup.pitcher.fullName),
      clean(lastPlayText(live.plays)),
    ];
    send({ DETAIL: fields.join('|'), PLAYS: buildMoments(live, gameData, sc, ls) });
    scheduleNextPoll();  // let the open game drive cadence, not just the schedule
  }, function (err) {
    console.log('[mlb] detail error: ' + err);
    scheduleNextPoll();  // retry promptly; don't strand the timer on errors
  });
}

// ---- polling ----

function scheduleNextPoll() {
  if (pollTimer) clearTimeout(pollTimer);
  var watchingLive = (openDetailPk !== 0 && openDetailState === 'L');
  var fast = lastAnyLive || watchingLive;
  pollTimer = setTimeout(poll, fast ? refreshSecs * 1000 : IDLE_MS);
}

function poll() {
  // Don't keep fetching a finished game — detail stopped at Final is correct.
  if (openDetailPk && openDetailState !== 'F') fetchDetail(openDetailPk);
  fetchSchedule();
}

// ---- transport ----

function send(msg) {
  Pebble.sendAppMessage(msg, null, function (e) {
    console.log('[mlb] send failed: ' + JSON.stringify(e));
  });
}

function sendShowTime() {
  send({ SHOW_TIME: showTime ? 1 : 0 });
}

// ---- Pebble lifecycle ----

Pebble.addEventListener('ready', function () {
  try {
    var info = Pebble.getActiveWatchInfo();
    watchPlatform = (info && info.platform) ? info.platform : '';
  } catch (e) { watchPlatform = ''; }
  loadSettings();
  send({ STATUS: ST_LOADING });
  sendShowTime();
  fetchSchedule();
});

Pebble.addEventListener('appmessage', function (e) {
  var p = e.payload || {};
  if (p.REQUEST_DETAIL) {
    openDetailPk = p.REQUEST_DETAIL;
    openDetailState = 'L';  // optimistic: start fast polling; first fetch corrects it
    fetchDetail(openDetailPk);
    scheduleNextPoll();
  } else if (p.REQUEST_LIST != null) {
    openDetailPk = 0;
    openDetailState = 0;
    send({ STATUS: ST_LOADING });
    fetchSchedule();
  }
});

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL(clay.generateUrl());
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) return;  // cancelled
  var dict = clay.getSettings(e.response, false);
  favoriteId = String(val(dict.FAVORITE_TEAM));
  var rs = parseInt(val(dict.REFRESH_SECS), 10);
  if (rs >= 5) refreshSecs = rs;
  showTime = !!val(dict.SHOW_TIME);
  console.log('[mlb] favorite=' + favoriteId + ' refresh=' + refreshSecs + 's showTime=' + showTime);
  sendShowTime();
  if (openDetailPk) fetchDetail(openDetailPk);  // apply right away if watching a game
  fetchSchedule();  // re-sort + reschedule poll at the new cadence
});
