#include <pebble.h>
#define MAX 60
enum { C_LISTS = 1, C_OPEN, C_TOGGLE, C_CLEAR, C_ROW, C_END, C_MSG };
typedef struct { char text[48]; bool done; } Row;
typedef struct { Window *win; MenuLayer *menu; Row rows[MAX]; int count; char status[64]; } Screen;
static Screen lists, items;

static void send(int cmd, int index) {
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) { vibes_double_pulse(); return; }
  dict_write_int32(it, MESSAGE_KEY_CMD, cmd);
  dict_write_int32(it, MESSAGE_KEY_INDEX, index);
  app_message_outbox_send();
}
static uint16_t num_rows(MenuLayer *m, uint16_t section, void *ctx) {
  Screen *s = ctx;
  return s->count ? s->count : 1;
}
static void draw_row(GContext *g, const Layer *cell, MenuIndex *i, void *ctx) {
  Screen *s = ctx;
  if (!s->count) { menu_cell_basic_draw(g, cell, s->status, NULL, NULL); return; }
  Row *r = &s->rows[i->row];
  GRect box = layer_get_bounds(cell);
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  GRect area = GRect(6, (box.size.h - 28) / 2 - 2, box.size.w - 12, 28);
  GColor color = menu_cell_layer_is_highlighted(cell) ? GColorWhite : GColorBlack;
  graphics_context_set_text_color(g, color);
  graphics_draw_text(g, r->text, font, area, GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
  if (r->done) {
    GSize size = graphics_text_layout_get_content_size(r->text, font, area,
      GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
    graphics_context_set_stroke_color(g, color);
    graphics_context_set_stroke_width(g, 3);
    int y = area.origin.y + 16;
    graphics_draw_line(g, GPoint(area.origin.x, y), GPoint(area.origin.x + size.w, y));
  }
}
static void select_click(MenuLayer *m, MenuIndex *i, void *ctx) {
  Screen *s = ctx;
  if (s == &lists) {
    if (!s->count) { send(C_LISTS, 0); return; }
    items.count = 0;
    snprintf(items.status, sizeof(items.status), "Loading...");
    window_stack_push(items.win, true);
    send(C_OPEN, i->row);
  } else if (s->count) {
    send(C_TOGGLE, i->row);
  }
}
static void long_click(MenuLayer *m, MenuIndex *i, void *ctx) {
  if (ctx == &items) { vibes_short_pulse(); send(C_CLEAR, 0); }
}
static void load(Window *w) {
  Screen *s = window_get_user_data(w);
  Layer *root = window_get_root_layer(w);
  s->menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s->menu, s, (MenuLayerCallbacks) {
    .get_num_rows = num_rows, .draw_row = draw_row,
    .select_click = select_click, .select_long_click = long_click });
  menu_layer_set_highlight_colors(s->menu, GColorDarkCandyAppleRed, GColorWhite);
  menu_layer_set_click_config_onto_window(s->menu, w);
  layer_add_child(root, menu_layer_get_layer(s->menu));
}
static void unload(Window *w) {
  Screen *s = window_get_user_data(w);
  menu_layer_destroy(s->menu);
  s->menu = NULL;
}
static void inbox(DictionaryIterator *it, void *ctx) {
  Tuple *cmd = dict_find(it, MESSAGE_KEY_CMD);
  if (!cmd) return;
  Screen *s = window_stack_get_top_window() == items.win ? &items : &lists;
  Tuple *text = dict_find(it, MESSAGE_KEY_TEXT);
  Tuple *n = dict_find(it, MESSAGE_KEY_INDEX);
  Tuple *done = dict_find(it, MESSAGE_KEY_DONE);
  Tuple *count = dict_find(it, MESSAGE_KEY_COUNT);
  // COUNT says which screen: 0 = lists, 1 = items
  if (count) s = count->value->int32 ? &items : &lists;
  if (cmd->value->int32 == C_ROW && n && text && n->value->int32 < MAX) {
    Row *r = &s->rows[n->value->int32];
    snprintf(r->text, sizeof(r->text), "%s", text->value->cstring);
    r->done = done && done->value->int32;
  } else if (cmd->value->int32 == C_END && n) {
    s->count = n->value->int32;
    snprintf(s->status, sizeof(s->status), "Empty");
  } else if (cmd->value->int32 == C_MSG && text) {
    s->count = 0;
    snprintf(s->status, sizeof(s->status), "%s", text->value->cstring);
  } else return;
  if (s->menu && cmd->value->int32 != C_ROW) menu_layer_reload_data(s->menu);
}
static void setup(Screen *s) {
  s->win = window_create();
  window_set_user_data(s->win, s);
  window_set_window_handlers(s->win, (WindowHandlers) { .load = load, .unload = unload });
  snprintf(s->status, sizeof(s->status), "Loading...");
}
int main(void) {
  setup(&lists); setup(&items);
  app_message_register_inbox_received(inbox);
  app_message_open(256, 64);
  window_stack_push(lists.win, true);
  app_event_loop();
  window_destroy(items.win); window_destroy(lists.win);
}
