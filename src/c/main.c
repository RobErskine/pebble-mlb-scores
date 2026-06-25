// MLB Scores -- a "Game Day" watchapp for Pebble Time 2 (emery).
//
// The phone (PebbleKit JS) does all the networking and parsing and ships the
// watch compact strings: a LIST of today's games, and a per-game DETAIL. The
// watch is a thin client -- it renders those strings and sends back small
// REQUEST_LIST / REQUEST_DETAIL messages.
//
//   List window  : MenuLayer, one game per row (logos + scores + state),
//                  ~3 rows fill the screen; SELECT drills into a game.
//   Detail window: live score, inning/outs, bases diagram, count, batter/
//                  pitcher, and the latest play. Refreshed by the phone while
//                  it is open. BACK returns to the list.
#include <pebble.h>
#include "teams.h"

// STATUS codes (mirror src/pkjs/index.js).
#define ST_OK 0
#define ST_LOADING 1
#define ST_EMPTY 2
#define ST_ERROR 3

#define MAX_GAMES 24
#define ABBR_LEN 5
#define ROW_H 74
#define LOGO_PX 26

// ---- game list model ----

typedef struct {
  uint32_t pk;
  uint16_t away_id, home_id;
  char away_abbr[ABBR_LEN], home_abbr[ABBR_LEN];
  char away_score[4], home_score[4];  // strings; empty before first pitch
  char state;                          // 'P' preview, 'L' live, 'F' final
  char inning[12];                     // "Top 7" / "7:05p" / "Final"
} Game;

static Game s_games[MAX_GAMES];
static int s_game_count = 0;
static int s_status = ST_LOADING;
static char s_list_buf[1600];

// ---- detail model ----

typedef struct {
  uint32_t pk;
  char away_abbr[ABBR_LEN], home_abbr[ABBR_LEN];
  uint16_t away_id, home_id;
  int away_r, home_r;
  char inning[12];
  int outs, balls, strikes;
  int b1, b2, b3;
  char batter[28], pitcher[28], last_play[96];
  char state;
  bool loaded;
} Detail;

static Detail s_detail;

// ---- scoring-moments model ----
// The detail screen scrolls through a game's history below a fixed header.
// pkjs builds the rows (newest first): for live games the current inning's plays
// (scoring or not) come first, then earlier scoring plays, ending with the game
// start. For finished games it's scoring plays 9th->1st, then game start.

#define MAX_MOMENTS 24
typedef struct {
  char tag[8];     // "Top 7" / "Bot 3" / "" for the game-start row
  char desc[144];  // play description (natural cap; MLB descriptions ~140 chars max)
  char score[10]; // "3-5" after a scoring play / start time on the game-start row
  char kind;      // 'S' scoring, 'P' current-inning non-scoring play, 'G' start
  int16_t y, h;   // computed layout within the scroll content
} Moment;

static Moment s_moments[MAX_MOMENTS];
static int s_moment_count = 0;
static char s_plays_buf[4096];
static int16_t s_header_h = 0;
static int16_t s_content_h = 0;

// ---- windows ----

static Window *s_list_window;
static MenuLayer *s_menu_layer;
static Window *s_detail_window;
static ScrollLayer *s_detail_scroll;
static Layer *s_detail_content;
static GPath *s_base_path;

#define TIME_BAR_H 16
#define PERSIST_SHOW_TIME 1
static bool  s_show_time = false;
static Layer *s_time_bar = NULL;

static const GPathInfo BASE_PATH_INFO = {
  4, (GPoint[]) {{0, -7}, {7, 0}, {0, 7}, {-7, 0}}
};

#define CONTENT_W 200
#define DETAIL_PAD 6
#define TEXT_W (CONTENT_W - 2 * DETAIL_PAD)

// ---- string parsing ----

// Copy the idx-th '|'-delimited field of `row` into out (NUL-terminated).
static void get_field(const char *row, int idx, char *out, size_t n) {
  int field = 0;
  size_t o = 0;
  out[0] = '\0';
  for (const char *p = row; ; p++) {
    char ch = *p;
    if (ch == '|' || ch == '\0') {
      if (field == idx) { out[o] = '\0'; return; }
      field++;
      o = 0;
      if (ch == '\0') return;
    } else if (field == idx && o < n - 1) {
      out[o++] = ch;
    }
  }
}

static int field_int(const char *row, int idx) {
  char tmp[12];
  get_field(row, idx, tmp, sizeof(tmp));
  return atoi(tmp);
}

// Parse the newline-delimited LIST payload into s_games.
static void parse_list(const char *str) {
  strncpy(s_list_buf, str, sizeof(s_list_buf) - 1);
  s_list_buf[sizeof(s_list_buf) - 1] = '\0';
  s_game_count = 0;

  char *line = s_list_buf;
  while (line && *line && s_game_count < MAX_GAMES) {
    char *nl = strchr(line, '\n');
    if (nl) *nl = '\0';

    Game *g = &s_games[s_game_count];
    g->pk = (uint32_t) field_int(line, 0);
    g->away_id = (uint16_t) field_int(line, 1);
    g->home_id = (uint16_t) field_int(line, 2);
    get_field(line, 3, g->away_abbr, sizeof(g->away_abbr));
    get_field(line, 4, g->home_abbr, sizeof(g->home_abbr));
    get_field(line, 5, g->away_score, sizeof(g->away_score));
    get_field(line, 6, g->home_score, sizeof(g->home_score));
    char st[4];
    get_field(line, 7, st, sizeof(st));
    g->state = st[0] ? st[0] : 'P';
    get_field(line, 8, g->inning, sizeof(g->inning));

    s_game_count++;
    line = nl ? nl + 1 : NULL;
  }
}

static void parse_detail(const char *row) {
  s_detail.pk = (uint32_t) field_int(row, 0);
  s_detail.away_id = (uint16_t) field_int(row, 1);
  s_detail.home_id = (uint16_t) field_int(row, 2);
  get_field(row, 3, s_detail.away_abbr, sizeof(s_detail.away_abbr));
  get_field(row, 4, s_detail.home_abbr, sizeof(s_detail.home_abbr));
  s_detail.away_r = field_int(row, 5);
  s_detail.home_r = field_int(row, 6);
  get_field(row, 7, s_detail.inning, sizeof(s_detail.inning));
  s_detail.outs = field_int(row, 8);
  s_detail.balls = field_int(row, 9);
  s_detail.strikes = field_int(row, 10);
  s_detail.b1 = field_int(row, 11);
  s_detail.b2 = field_int(row, 12);
  s_detail.b3 = field_int(row, 13);
  get_field(row, 14, s_detail.batter, sizeof(s_detail.batter));
  get_field(row, 15, s_detail.pitcher, sizeof(s_detail.pitcher));
  get_field(row, 16, s_detail.last_play, sizeof(s_detail.last_play));
  // Mirror the list's state char by looking at the inning text:
  // "Final"/"F/10" -> F, "Top"/"Bot"/"Live" -> L, start time (digit) -> P.
  char c0 = s_detail.inning[0];
  if (c0 == 'F') {
    s_detail.state = 'F';
  } else if (c0 == 'T' || c0 == 'B' || c0 == 'L') {
    s_detail.state = 'L';
  } else {
    s_detail.state = 'P';
  }
  s_detail.loaded = true;
}

// Parse the newline-delimited PLAYS payload into s_moments. Each row is
// "tag|desc|score|kind".
static void parse_plays(const char *str) {
  strncpy(s_plays_buf, str, sizeof(s_plays_buf) - 1);
  s_plays_buf[sizeof(s_plays_buf) - 1] = '\0';
  s_moment_count = 0;

  char *line = s_plays_buf;
  while (line && *line && s_moment_count < MAX_MOMENTS) {
    char *nl = strchr(line, '\n');
    if (nl) *nl = '\0';

    Moment *m = &s_moments[s_moment_count];
    get_field(line, 0, m->tag, sizeof(m->tag));
    get_field(line, 1, m->desc, sizeof(m->desc));
    get_field(line, 2, m->score, sizeof(m->score));
    char k[4];
    get_field(line, 3, k, sizeof(k));
    m->kind = k[0] ? k[0] : 'S';

    s_moment_count++;
    line = nl ? nl + 1 : NULL;
  }
}

// ---- outbox ----

static void send_request_list(void) {
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) == APP_MSG_OK) {
    dict_write_uint8(it, MESSAGE_KEY_REQUEST_LIST, 1);
    app_message_outbox_send();
  }
}

static void send_request_detail(uint32_t pk) {
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) == APP_MSG_OK) {
    dict_write_uint32(it, MESSAGE_KEY_REQUEST_DETAIL, pk);
    app_message_outbox_send();
  }
}

// ---- detail window (fixed header + scrollable scoring moments) ----

static void draw_base(GContext *ctx, int cx, int cy, bool filled) {
  gpath_move_to(s_base_path, GPoint(cx, cy));
  if (filled) {
    graphics_context_set_fill_color(ctx, GColorWhite);
    gpath_draw_filled(ctx, s_base_path);
  }
  graphics_context_set_stroke_color(ctx, GColorWhite);
  gpath_draw_outline(ctx, s_base_path);
}

// Header height depends on whether the live extras (bases/count/batter) show.
static int16_t header_height(void) {
  return (s_detail.state == 'L') ? 174 : 78;
}

// Draw the fixed header (logos + score + status, plus live extras) at the top of
// the scroll content.
static void draw_header(GContext *ctx) {
  graphics_context_set_text_color(ctx, GColorWhite);

  uint32_t al = team_logo_resource(s_detail.away_id);
  uint32_t hl = team_logo_resource(s_detail.home_id);
  if (al) {
    GBitmap *bm = gbitmap_create_with_resource(al);
    graphics_draw_bitmap_in_rect(ctx, bm, GRect(8, 6, LOGO_PX, LOGO_PX));
    gbitmap_destroy(bm);
  }
  if (hl) {
    GBitmap *bm = gbitmap_create_with_resource(hl);
    graphics_draw_bitmap_in_rect(ctx, bm, GRect(CONTENT_W - 8 - LOGO_PX, 6, LOGO_PX, LOGO_PX));
    gbitmap_destroy(bm);
  }

  char score[16];
  snprintf(score, sizeof(score), "%d - %d", s_detail.away_r, s_detail.home_r);
  graphics_draw_text(ctx, score, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD),
                     GRect(40, 2, CONTENT_W - 80, 32), GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);

  graphics_draw_text(ctx, s_detail.away_abbr, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                     GRect(2, 34, 44, 16), GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, s_detail.home_abbr, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                     GRect(CONTENT_W - 46, 34, 44, 16), GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);

  char line[24];
  if (s_detail.state == 'L') {
    snprintf(line, sizeof(line), "%s   %d out%s", s_detail.inning, s_detail.outs,
             s_detail.outs == 1 ? "" : "s");
  } else if (s_detail.state == 'F') {
    snprintf(line, sizeof(line), "Final");
  } else {
    snprintf(line, sizeof(line), "%s", s_detail.inning);
  }
  graphics_draw_text(ctx, line, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                     GRect(0, 52, CONTENT_W, 24), GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);

  if (s_detail.state == 'L') {
    int cx = 60, cy = 104;
    draw_base(ctx, cx, cy - 16, s_detail.b2);  // 2nd
    draw_base(ctx, cx + 16, cy, s_detail.b1);  // 1st
    draw_base(ctx, cx - 16, cy, s_detail.b3);  // 3rd

    char count[8];
    snprintf(count, sizeof(count), "%d-%d", s_detail.balls, s_detail.strikes);
    graphics_draw_text(ctx, count, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD),
                       GRect(120, 86, 76, 32), GTextOverflowModeFill,
                       GTextAlignmentCenter, NULL);
    graphics_draw_text(ctx, "B-S", fonts_get_system_font(FONT_KEY_GOTHIC_14),
                       GRect(120, 118, 76, 16), GTextOverflowModeFill,
                       GTextAlignmentCenter, NULL);

    if (s_detail.batter[0]) {
      char t[40];
      snprintf(t, sizeof(t), "AB: %s", s_detail.batter);
      graphics_draw_text(ctx, t, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(6, 138, TEXT_W, 18), GTextOverflowModeFill,
                         GTextAlignmentLeft, NULL);
    }
    if (s_detail.pitcher[0]) {
      char t[40];
      snprintf(t, sizeof(t), "P: %s", s_detail.pitcher);
      graphics_draw_text(ctx, t, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(6, 156, TEXT_W, 18), GTextOverflowModeFill,
                         GTextAlignmentLeft, NULL);
    }
  }

  // Divider under the header.
  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_draw_line(ctx, GPoint(0, header_height() - 1),
                     GPoint(CONTENT_W, header_height() - 1));
}

static void draw_moment(GContext *ctx, const Moment *m) {
  if (m->kind == 'G') {
    char t[48];
    if (m->score[0]) snprintf(t, sizeof(t), "Game started · %s", m->score);
    else             snprintf(t, sizeof(t), "Game started");
    graphics_context_set_text_color(ctx, GColorLightGray);
    graphics_draw_text(ctx, t, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                       GRect(6, m->y + 4, TEXT_W, 20), GTextOverflowModeFill,
                       GTextAlignmentCenter, NULL);
    return;
  }

  // Sub-line: inning tag (left) + score badge (right) for scoring plays.
  graphics_context_set_text_color(ctx, GColorYellow);
  graphics_draw_text(ctx, m->tag, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                     GRect(6, m->y, TEXT_W, 16), GTextOverflowModeFill,
                     GTextAlignmentLeft, NULL);
  if (m->score[0]) {
    graphics_draw_text(ctx, m->score, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                       GRect(6, m->y, TEXT_W, 16), GTextOverflowModeFill,
                       GTextAlignmentRight, NULL);
  }

  // Description (wrapped).
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, m->desc, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                     GRect(6, m->y + 18, TEXT_W, m->h - 22), GTextOverflowModeWordWrap,
                     GTextAlignmentLeft, NULL);

  // Divider.
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_draw_line(ctx, GPoint(6, m->y + m->h - 3),
                     GPoint(CONTENT_W - 6, m->y + m->h - 3));
}

// Compute each moment's y/height and the total scroll-content height.
static void detail_layout(void) {
  s_header_h = header_height();
  GFont fdesc = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  int16_t y = s_header_h + 4;

  for (int i = 0; i < s_moment_count; i++) {
    Moment *m = &s_moments[i];
    int subh = 18, desch = 0;
    if (m->kind == 'G') {
      subh = 0;
      desch = 24;
    } else if (m->desc[0]) {
      GSize sz = graphics_text_layout_get_content_size(
          m->desc, fdesc, GRect(0, 0, TEXT_W, 400),
          GTextOverflowModeWordWrap, GTextAlignmentLeft);
      desch = sz.h;
    }
    m->y = y;
    m->h = (int16_t)(subh + desch + 8);
    y += m->h;
  }
  s_content_h = (int16_t)(y + 4);
}

static void detail_content_update(Layer *layer, GContext *ctx) {
  if (!s_detail.loaded) {
    graphics_context_set_text_color(ctx, GColorWhite);
    graphics_draw_text(ctx, "Loading…", fonts_get_system_font(FONT_KEY_GOTHIC_24),
                       GRect(0, 90, CONTENT_W, 30), GTextOverflowModeFill,
                       GTextAlignmentCenter, NULL);
    return;
  }
  draw_header(ctx);
  for (int i = 0; i < s_moment_count; i++) draw_moment(ctx, &s_moments[i]);
}

// Re-run layout and resize the scroll content (called when data arrives).
static void detail_refresh_layout(void) {
  if (!s_detail_content || !s_detail_scroll) return;
  detail_layout();
  // Fill at least the visible scroll area (adjusted for the time bar if shown).
  GRect sf = layer_get_frame(scroll_layer_get_layer(s_detail_scroll));
  int16_t h = s_content_h < sf.size.h ? sf.size.h : s_content_h;
  layer_set_frame(s_detail_content, GRect(0, 0, CONTENT_W, h));
  scroll_layer_set_content_size(s_detail_scroll, GSize(CONTENT_W, h));
  layer_mark_dirty(s_detail_content);
}

static void time_bar_update_proc(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  char buf[8];
  clock_copy_time_string(buf, sizeof(buf));
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, buf, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                     GRect(0, 1, b.size.w, TIME_BAR_H - 2),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_draw_line(ctx, GPoint(0, TIME_BAR_H - 1), GPoint(b.size.w, TIME_BAR_H - 1));
}

static void time_bar_tick(struct tm *tick_time, TimeUnits units_changed) {
  if (s_time_bar) layer_mark_dirty(s_time_bar);
}

static void apply_show_time(void) {
  if (!s_detail_scroll || !s_time_bar) return;
  int16_t top = s_show_time ? TIME_BAR_H : 0;
  Layer *root = window_get_root_layer(s_detail_window);
  GRect b = layer_get_bounds(root);
  layer_set_frame(scroll_layer_get_layer(s_detail_scroll),
                  GRect(0, top, b.size.w, b.size.h - top));
  layer_set_hidden(s_time_bar, !s_show_time);
  if (s_show_time) {
    tick_timer_service_subscribe(MINUTE_UNIT, time_bar_tick);
    layer_mark_dirty(s_time_bar);
  } else {
    tick_timer_service_unsubscribe();
  }
}

static void detail_window_load(Window *window) {
  window_set_background_color(window, GColorBlack);
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);

  s_detail_scroll = scroll_layer_create(b);  // frame adjusted by apply_show_time()
  scroll_layer_set_click_config_onto_window(s_detail_scroll, window);  // UP/DOWN scroll
  scroll_layer_set_shadow_hidden(s_detail_scroll, true);

  s_detail_content = layer_create(GRect(0, 0, b.size.w, b.size.h));
  layer_set_update_proc(s_detail_content, detail_content_update);
  scroll_layer_add_child(s_detail_scroll, s_detail_content);
  layer_add_child(root, scroll_layer_get_layer(s_detail_scroll));

  // Time bar sits above the scroll layer (added after so it paints on top).
  s_time_bar = layer_create(GRect(0, 0, b.size.w, TIME_BAR_H));
  layer_set_update_proc(s_time_bar, time_bar_update_proc);
  layer_add_child(root, s_time_bar);

  apply_show_time();  // set frame inset, hidden state, and tick subscription

  if (s_detail.loaded) detail_refresh_layout();
}

static void detail_window_unload(Window *window) {
  tick_timer_service_unsubscribe();
  layer_destroy(s_time_bar);
  s_time_bar = NULL;
  layer_destroy(s_detail_content);
  s_detail_content = NULL;
  scroll_layer_destroy(s_detail_scroll);
  s_detail_scroll = NULL;
  s_detail.pk = 0;
  // Tell the phone we're back on the list so it resumes list polling.
  send_request_list();
}

static void show_detail(const Game *g) {
  s_detail.loaded = false;
  s_detail.pk = g->pk;
  s_detail.away_id = g->away_id;
  s_detail.home_id = g->home_id;
  strncpy(s_detail.away_abbr, g->away_abbr, sizeof(s_detail.away_abbr));
  strncpy(s_detail.home_abbr, g->home_abbr, sizeof(s_detail.home_abbr));
  s_detail.last_play[0] = '\0';
  s_moment_count = 0;

  window_stack_push(s_detail_window, true);  // reusable window, created in init()
  send_request_detail(g->pk);
}

// ---- list window (MenuLayer) ----

static uint16_t menu_num_rows(MenuLayer *ml, uint16_t section, void *ctx) {
  return s_game_count > 0 ? s_game_count : 1;
}

static int16_t menu_cell_height(MenuLayer *ml, MenuIndex *idx, void *ctx) {
  return s_game_count > 0 ? ROW_H : 120;
}

static const char *status_message(void) {
  switch (s_status) {
    case ST_EMPTY: return "No games today";
    case ST_ERROR: return "Can't reach MLB\nCheck phone connection";
    default:       return "Loading…";
  }
}

static void draw_team_line(GContext *ctx, GRect b, int y, uint16_t team_id,
                           const char *abbr, const char *score, GColor text) {
  uint32_t res = team_logo_resource(team_id);
  if (res) {
    GBitmap *bm = gbitmap_create_with_resource(res);
    graphics_draw_bitmap_in_rect(ctx, bm, GRect(6, y, LOGO_PX, LOGO_PX));
    gbitmap_destroy(bm);
  }
  graphics_context_set_text_color(ctx, text);
  graphics_draw_text(ctx, abbr, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     GRect(38, y - 2, 90, 28), GTextOverflowModeFill,
                     GTextAlignmentLeft, NULL);
  graphics_draw_text(ctx, score, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     GRect(b.size.w - 58, y - 2, 52, 28), GTextOverflowModeFill,
                     GTextAlignmentRight, NULL);
}

static void menu_draw_row(GContext *ctx, const Layer *cell_layer,
                          MenuIndex *idx, void *ctx2) {
  GRect b = layer_get_bounds(cell_layer);
  bool hl = menu_cell_layer_is_highlighted(cell_layer);
  GColor text = hl ? GColorWhite : GColorBlack;

  if (s_game_count == 0) {
    graphics_context_set_text_color(ctx, text);
    graphics_draw_text(ctx, status_message(), fonts_get_system_font(FONT_KEY_GOTHIC_24),
                       GRect(6, 30, b.size.w - 12, 80), GTextOverflowModeWordWrap,
                       GTextAlignmentCenter, NULL);
    return;
  }

  Game *g = &s_games[idx->row];
  draw_team_line(ctx, b, 4, g->away_id, g->away_abbr, g->away_score, text);
  draw_team_line(ctx, b, 32, g->home_id, g->home_abbr, g->home_score, text);

  graphics_context_set_text_color(ctx, text);
  graphics_draw_text(ctx, g->inning, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                     GRect(38, 56, b.size.w - 44, 16), GTextOverflowModeFill,
                     GTextAlignmentLeft, NULL);
}

static void menu_select(MenuLayer *ml, MenuIndex *idx, void *ctx) {
  if (s_game_count == 0) return;
  show_detail(&s_games[idx->row]);
}

static void list_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  s_menu_layer = menu_layer_create(b);
  menu_layer_set_callbacks(s_menu_layer, NULL, (MenuLayerCallbacks) {
    .get_num_rows = menu_num_rows,
    .get_cell_height = menu_cell_height,
    .draw_row = menu_draw_row,
    .select_click = menu_select,
  });
  menu_layer_set_click_config_onto_window(s_menu_layer, window);
  layer_add_child(root, menu_layer_get_layer(s_menu_layer));
}

static void list_window_unload(Window *window) {
  menu_layer_destroy(s_menu_layer);
  s_menu_layer = NULL;
}

// ---- AppMessage inbox ----

static void inbox_received(DictionaryIterator *it, void *ctx) {
  Tuple *t;
  if ((t = dict_find(it, MESSAGE_KEY_STATUS))) {
    s_status = t->value->int32;
  }
  if ((t = dict_find(it, MESSAGE_KEY_LIST))) {
    parse_list(t->value->cstring);
    s_status = ST_OK;
    if (s_menu_layer) menu_layer_reload_data(s_menu_layer);
  } else if (s_menu_layer) {
    // STATUS changed without a new list -> refresh the message row.
    menu_layer_reload_data(s_menu_layer);
  }
  if ((t = dict_find(it, MESSAGE_KEY_DETAIL))) {
    uint32_t pk = (uint32_t) field_int(t->value->cstring, 0);
    if (pk == s_detail.pk) {
      parse_detail(t->value->cstring);
      Tuple *pt = dict_find(it, MESSAGE_KEY_PLAYS);
      if (pt) parse_plays(pt->value->cstring);
      detail_refresh_layout();
    }
  }
  if ((t = dict_find(it, MESSAGE_KEY_SHOW_TIME))) {
    s_show_time = t->value->uint8 ? true : false;
    persist_write_bool(PERSIST_SHOW_TIME, s_show_time);
    apply_show_time();
    if (s_detail.loaded) detail_refresh_layout();
  }
}

// ---- lifecycle ----

static void init(void) {
  s_base_path = gpath_create(&BASE_PATH_INFO);
  if (persist_exists(PERSIST_SHOW_TIME)) {
    s_show_time = persist_read_bool(PERSIST_SHOW_TIME);
  }

  app_message_register_inbox_received(inbox_received);
  app_message_open(6144, 256);  // large inbox: LIST + DETAIL + PLAYS (longer descs)

  s_list_window = window_create();
  window_set_window_handlers(s_list_window, (WindowHandlers) {
    .load = list_window_load,
    .unload = list_window_unload,
  });

  s_detail_window = window_create();
  window_set_window_handlers(s_detail_window, (WindowHandlers) {
    .load = detail_window_load,
    .unload = detail_window_unload,
  });

  window_stack_push(s_list_window, true);

  send_request_list();  // pull fresh games now that the inbox is open
}

static void deinit(void) {
  if (s_detail_window) window_destroy(s_detail_window);
  if (s_list_window) window_destroy(s_list_window);
  if (s_base_path) gpath_destroy(s_base_path);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
