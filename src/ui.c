#include "zse.h"
static const char *const names[] = {
    "PENCIL", "ERASER",    "FILL",   "PICK",      "LINE",       "RECT",    "FLIP X", "FLIP Y",
    "ROTATE", "CLEAR",     "COPY",   "PASTE",     "UNDO",       "REDO",    "NEW",    "OPEN",
    "SAVE",   "SAVE AS",   "QUIT",   "TILES",     "COLOR",      "PREVIEW", "GRID",   "HELP",
    "INSERT", "DUPLICATE", "REMOVE", "MOVE LEFT", "MOVE RIGHT", "APPEND"};
static const zui_dropdown_tab tabs[] = {
    {"FILE", 26, 45, 0, 5}, {"EDIT", 71, 45, 5, 6},
    {"TOOLS", 116, 45, 11, 9}, {"TILES", 161, 45, 20, 7},
    {"PALETTE", 206, 45, 27, 2}, {"HELP", 251, 30, 29, 1}};
static const byte actions[] = {
    NEW,         OPEN,     SAVE,        AS,        QUIT,      UNDO,   REDO,       COPY,  PASTE, CLEAR,
    GRID,        PEN,      ERASE,       FILL,      PICK,      LINE,   RECT,       FLIPX, FLIPY, ROTATE,
    INSERT_TILE, DUPLICATE, REMOVE_TILE, MOVE_LEFT, MOVE_RIGHT, APPEND_TILE, BROWSE, COLOR, VIEW, GUIDE};
static const char *const shortcuts[] = {
    "N", "O", "F2", "A", "Q", "U", "J", "C", "V", "Del", "G",
    "P", "E", "F", "I", "L", "R", "X", "Y", "T",
    "Ins", "D", "Shift+Del", 0, 0, 0, "F3", "F4", "F5", "F1"
};
static void menu_item(byte index, zui_dropdown_item *item) {
  item->command = actions[index];
  item->label = names[item->command];
  item->shortcut = shortcuts[index];
  item->checked = item->command == GRID ? grid : item->command <= RECT && item->command == tool;
}
static void restore_menu(const zui_rect *);
const zui_dropdown_bar editor_menu = {&editor_ui, tabs, menu_item, restore_menu, 6, 68};
static void frame(word x, byte y, word w, byte h, byte c) {
  zui_rect r = {x,y,w,h};
  zui_frame(&editor_ui, r, c);
}
static void button(word x, byte y, word w, const char *text, byte active) {
  zui_rect r = {x,y,w,12};
  zui_button(&editor_ui, r, text, active);
}
static byte thumb[256];
static byte index_of(byte v) { return depth == 4 ? (bank << 4) | v : v; }
static byte paper(byte v, byte alt) { return v ? display[index_of(v)] : (alt ? PANEL : EDGE); }
static void thumbnail(word n, word x, byte y) {
  byte row[16];
  read_tile(n, thumb);
  for (byte j = 0; j < 16; j++) {
    for (byte i = 0; i < 16; i++)
      row[i] = paper(thumb[j * 16 + i], (i ^ j) & 1);
    span(x, y + j, row, 16, 1);
  }
}
static byte previous[256], last, oldanchor;
static word thumb_x;
static void cell(word p) {
  byte v = pixels[p], i = p & 15, j = p >> 4;

  byte c = paper(v, (i ^ j) & 1);
  word x = 24 + 10 * i;
  byte y = 12 + 10 * j;
  box(x, y, 10 - grid, 10 - grid, c);
  box(202 + i, 30 + j, 1, 1, c);
  box(246 + 3 * i, 14 + 3 * j, 3, 3, c);
  box(thumb_x + i, 174 + j, 1, 1, c);
  previous[p] = v;
}
static void canvas_selection(void) {
  if (anchored)
    frame(24 + (anchor & 15) * 10, 12 + (anchor >> 4) * 10, 9, 9, GOLD);
  if (!focus) {
    word x = 24 + (pos & 15) * 10;
    byte y = 12 + (pos >> 4) * 10;
    frame(x, y, 9, 9, BG);
    frame(x + 1, y + 1, 7, 7, WHITE);
  }
}
static void canvas(byte all) {
  thumb_x = 22 + 20 * (tile % STRIP_SIZE);
  if (all == MOVE) {
    if (last != pos)
      cell(last);
    cell(pos);
  } else
    for (word p = 0; p < 256; p++) {
      if (all || previous[p] != pixels[p] || p == last || p == pos || p == oldanchor || p == anchor)
        cell(p);
    }
  canvas_selection();
  last = pos;
  oldanchor = anchor;
}
// Eight scanlines per tool glyph, most significant pixel first.
static void tools(void) {
  static const byte icon[10][8] = {
      {3, 7, 14, 28, 56, 112, 96, 128}, {14, 17, 33, 66, 164, 88, 48, 127},
      {16, 40, 84, 138, 68, 41, 17, 3}, {3, 7, 14, 20, 40, 80, 96, 128},
      {3, 3, 4, 8, 16, 32, 192, 192},   {255, 129, 129, 129, 129, 129, 129, 255},
      {0, 36, 66, 255, 255, 66, 36, 0}, {24, 60, 90, 24, 24, 90, 60, 24},
      {60, 66, 129, 1, 5, 7, 15, 0},    {32, 96, 254, 97, 33, 1, 2, 60}};
  for (byte i = 0; i < 10; i++) {
    byte row[8], bg = i == tool ? MINT : EDGE;
    byte y = 15 + i * 16;
    button(2, y, 19, "", i == tool);
    for (byte j = 0; j < 8; j++) {
      for (byte k = 0; k < 8; k++)
        row[k] = (icon[i][j] & (128 >> k)) ? (i == tool ? BG : WHITE) : bg;
      span(7, y + 2 + j, row, 8, 1);
    }
  }
}
static void swatch(byte i) {
  zui_rect r = {depth == 4 ? 192 + 16 * (i & 7) : 188 + 8 * (i & 15),
                depth == 4 ? 86 + 17 * (i >> 3) : 64 + 6 * (i >> 4),
                depth == 4 ? 15 : 7, depth == 4 ? 15 : 5};
  zui_rect visible;
  visible = r;
  if (!video_crop(&visible))
    return;
  zui_swatch(&editor_ui, r, display[index_of(i)], !i, i == ink ? 1 + focus : 0);
}
static void ink_info(void) {
  byte missing = index_of(ink) >= colors;
  if (depth == 4) {
    number(234, 126, index_of(ink), GOLD, PANEL);
    label(258, 126, !ink ? "CLEAR   " : missing ? "F4 ADD  " : "        ", MINT, PANEL);
  } else {
    number(220, 163, ink, GOLD, PANEL);
    label(257, 163, !ink ? "CLEAR   " : missing ? "F4 ADD  " : "F4 COLOR", MINT, PANEL);
  }
}
void highlight(byte before) {
  swatch(before);
  swatch(ink);
  ink_info();
}
static void swatches(void) {
  box(184, 64, 136, 108, PANEL);
  if (depth == 4) {
    label(192, 70, "BANK", MINT, PANEL);
    number(224, 70, bank, WHITE, PANEL);
    button(270, 67, 18, "<", 0);
    button(292, 67, 18, ">", 0);
    label(192, 126, "COLOR", WHITE, PANEL);

    button(192, 140, 50, "F4 RGB", 0);
    button(248, 140, 64, "PREVIEW", 0);
  }
  for (word i = 0; i < (depth == 4 ? 16 : 256); i++) {
    swatch(i);
  }
  if (depth == 8) {
    label(196, 163, "INK", WHITE, PANEL);
  }
  ink_info();
}
static void strip(void) {
  word start = STRIP_START;
  zui_fill(&editor_ui, editor_ui.layout->strip, BG);
  button(1, 176, 16, "<", 0);
  button(303, 176, 16, ">", 0);
  for (byte i = 0; i < STRIP_SIZE && i + start < count; i++) {
    word x = 22 + i * 20;
    if (start + i == tile) {
      zui_rect r = {x - 2,172,20,20};
      zui_selection(&editor_ui, r, 1);
    }
    thumbnail(start + i, x, 174);
  }
  if (count <= start + STRIP_SIZE && count < tile_limit(depth))
    button(21 + 20 * (count - start), 176, 17, "+", 1);
}
void paint_status(void) {
  char shortname[14];
  const char *s = filename;
  for (const char *p = filename; *p; p++)
    if (*p == '/')
      s = p + 1;
  strncpy(shortname, *s ? s : "UNTITLED", 13);
  shortname[13] = 0;
  zui_status(&editor_ui);
  label(2, 193, shortname, WHITE, PANEL);
  if (dirty)
    label(82, 193, "*", GOLD, PANEL);
  number(94, 193, tile + 1, MINT, PANEL);
  label(112, 193, "/", EDGE, PANEL);
  number(118, 193, count, WHITE, PANEL);
  label(146, 193, names[tool], GOLD, PANEL);
  label(193, 193, "X", MINT, PANEL);
  number(201, 193, pos & 15, WHITE, PANEL);
  label(224, 193, "Y", MINT, PANEL);
  number(232, 193, pos >> 4, WHITE, PANEL);
  label(274, 193, "F1 HELP", WHITE, PANEL);
}
static void previews(void) {
  box(184, 12, 136, 52, PANEL);
  label(204, 17, "1X", MINT, PANEL);
  label(204, 52, "3X >", MINT, PANEL);
  frame(201, 29, 18, 18, BG);
  frame(245, 13, 50, 50, BG);
}
static void workspace(void) {
  box(0, 0, 320, 200, BG);
  zui_fill(&editor_ui, editor_ui.layout->header, PANEL);
  zui_dropdown_tabs(&editor_menu);
  label(4, 2, "ZSE", MINT, PANEL);
  label(282, 2, depth == 4 ? "4 BPP" : "8 BPP", GOLD, PANEL);
  previews();
  tools();
  swatches();
  strip();
  canvas(1);
  paint_status();
}
static byte overlaps(const zui_rect *area, word x, byte y, word w, byte h) {
  return x < area->x + area->w && x + w > area->x &&
      y < area->y + area->h && y + h > area->y;
}
static void restore_canvas(void) {
  zui_rect area = {24, 12, 160, 160};
  byte row[160];
  byte left, right, bottom, y;
  if (!video_crop(&area))
    return;
  left = area.x - 24;
  right = left + area.w;
  y = area.y - 12;
  bottom = y + area.h;
  while (y < bottom) {
    byte tile_y = y / 10, end = (tile_y + 1) * 10;
    for (byte x = left / 10; x * 10 < right; ++x) {
      byte c = paper(pixels[tile_y * 16 + x], (x ^ tile_y) & 1);
      memset(row + x * 10, c, 10 - grid);
      if (grid)
        row[x * 10 + 9] = BG;
    }
    while (y < end && y < bottom) {
      if (grid && y == end - 1)
        box(area.x, 12 + y, area.w, 1, BG);
      else
        span(area.x, 12 + y, row + left, area.w, 1);
      ++y;
    }
  }
  canvas_selection();
}
static void restore_menu(const zui_rect *area) {
  video_clip(area);
  if (overlaps(area, 0, 12, 24, 160)) {
    box(0, 12, 24, 160, BG);
    tools();
  }
  restore_canvas();
  if (overlaps(area, 184, 64, 136, 108))
    swatches();
  if (overlaps(area, 184, 12, 136, 52)) {
    previews();
    for (byte y = 0; y < 16; ++y) {
      if (overlaps(area, 202, 30 + y, 16, 1) || overlaps(area, 246, 14 + 3 * y, 48, 3)) {
        byte row[16], zoom[48];
        for (byte x = 0; x < 16; ++x) {
          row[x] = paper(pixels[y * 16 + x], (x ^ y) & 1);
          memset(zoom + 3 * x, row[x], 3);
        }
        span(202, 30 + y, row, sizeof row, 1);
        for (byte j = 0; j < 3; ++j)
          span(246, 14 + 3 * y + j, zoom, sizeof zoom, 1);
      }
    }
  }
  video_clip(0);
}
void restore_dialog(void) {
  zui_rect area;
  area = editor_ui.layout->modal;
  area.w += 2;
  area.h += 2;
  restore_menu(&area);
  if (area.y + area.h > editor_ui.layout->strip.y) {
    video_clip(&area);
    strip();
    video_clip(0);
  }
}
static void browser(void) {
  word start = browse / 128 * 128;
  box(0, 0, 320, 200, BG);
  label(4, 4, "TILES", MINT, BG);
  number(48, 4, browse + 1, WHITE, BG);
  label(70, 4, "/", EDGE, BG);
  number(78, 4, count, WHITE, BG);
  button(256, 1, 24, "<", 0);
  button(286, 1, 24, ">", 0);
  for (byte i = 0; i < 128 && i + start < count; i++) {
    word x = 2 + 20 * (i & 15);
    byte y = 20 + 20 * (i >> 4);
    if (start + i == browse) {
      zui_rect r = {x - 2,y - 2,20,20};
      zui_selection(&editor_ui, r, 1);
    }
    thumbnail(start + i, x, y);
  }
  label(6, 186, "ARROWS  PGUP/DN   ENTER SELECT   ESC BACK", WHITE, BG);
}
void move_browser(word before) {
  if ((before >> 7) != (browse >> 7)) {
    browser();
    return;
  }
  frame(20 * (before & 15), 18 + 20 * ((before >> 4) & 7), 20, 20, BG);
  frame(20 * (browse & 15), 18 + 20 * ((browse >> 4) & 7), 20, 20, MINT);
  number(48, 4, browse + 1, WHITE, BG);
}
static void exact(void) {
  byte row[160];
  box(0, 0, 320, 200, 0);
  for (byte j = 0; j < 16; j++) {
    for (byte i = 0; i < 16; i++)
      memset(row + i * 10, index_of(pixels[j * 16 + i]), 10);
    for (byte k = 0; k < 10; k++)
      span(80, 20 + j * 10 + k, row, 160, 1);
  }
  palette(1);
}
static const char *const help[] = {
    "ARROWS MOVE   SPACE DRAW   BKSP ERASE", "P PEN   E ERASE   F FILL   I PICK",
    "L LINE   R RECT   SPACE AT BOTH ENDS",  "X Y FLIP   T ROTATE   DEL CLEAR",
    "C COPY   V PASTE   U UNDO   J REDO",    "[ ] INK   TAB PALETTE   - + BANK",
    "PGUP/DN TILE   F3 BROWSE   G GRID",     "F4 RGB   F5 TRUE COLOR   F10 MENU",
    "N NEW   O OPEN   F2 SAVE   A SAVE AS",  "Q QUIT   ESC CANCEL   * UNSAVED",
    "INS ADD   D DUPLICATE   SH-DEL REMOVE", "SHIFT + LEFT/RIGHT MOVE TILE"};
void format_controls(void) {
  button(38, 54, 92, "4 BPP", bits == 4);
  button(144, 54, 92, "8 BPP", bits == 8);
  label(38, 84, "TILES", WHITE, PANEL);
  number(89, 84, candidate, GOLD, PANEL);
}
static const zui_form_field path_fields[] = {
    {ZUI_FORM_TEXT, "ZTS  (INCLUDE EXTENSION)", path, PATH_MAX, 0, 0, 0},
    {ZUI_FORM_TEXT, "ZTP  (BLANK FOR AUTO)", pal, PATH_MAX, 0, 0, 0},
};
zui_form path_form;
zui_form_state path_state;

void path_form_begin(void) {
  path_form.area = editor_ui.layout->modal;
  path_form.title = names[action];
  path_form.fields = path_fields;
  path_form.count = sizeof path_fields / sizeof path_fields[0];
  memset(&path_state, 0, sizeof path_state);
}
void path_form_message(const char *message) {
  box(36, 129, 246, 7, PANEL);
  label(36, 129, message ? message : "TAB FIELD   CTRL-U CLEAR   ENTER OK",
        message ? GOLD : MINT, PANEL);
}
void color_controls(void) {
  preview_color(draft);
  box(203, 30, 77, 13, 0);
  frame(202, 29, 79, 15, WHITE);
  const char *channels[] = {"R", "G", "B"};
  for (byte i = 0; i < 3; i++) {
    byte v = i == 0 ? draft >> 11 : i == 1 ? (draft >> 5) & 63 : draft & 31;
    byte y = 56 + i * 28;
    label(40, y, channels[i], i == channel ? GOLD : WHITE, PANEL);
    zui_rect bar = {64,y,192,8};
    zui_meter(&editor_ui, bar, 1 + v * (i == 1 ? 3 : 6), i == channel);
    number(264, y, v, WHITE, PANEL);
  }
}
static void dialog(void) {
  if (mode == PATH_INPUT)
    zui_form_draw(&editor_ui, &path_form, &path_state);
  else
    zui_dialog(&editor_ui, editor_ui.layout->modal,
        mode == HELP ? "KEYS" : mode == RGB ? "RGB565" : mode == NOTICE ? "ZSE" : names[action]);
  if (mode == HELP) {
    for (byte i = 0; i < sizeof(help) / sizeof(help[0]); i++)
      label(35, 44 + i * 9, help[i], WHITE, PANEL);
  } else if (mode == RGB) {
    color_controls();
    label(40, 134, "ARROWS ADJUST    ENTER APPLY", WHITE, PANEL);
  } else if (mode == PATH_INPUT) {
    path_form_message(0);
  } else if (mode == FORMAT) {
    format_controls();
    if (action == NEW) {
      button(130, 81, 24, "-", 0);
      button(162, 81, 24, "+", 0);
    }
    label(38, 115,
          action == NEW ? "UP/DOWN COUNT   LEFT/RIGHT DEPTH" : "RAW ONLY   LEFT/RIGHT DEPTH", WHITE,
          PANEL);
    if (action == OPEN)
      label(38, 130, "CHECK DEPTH BEFORE EDITING", GOLD, PANEL);
  } else {
    label(35, 83, message, GOLD, PANEL);
    if (mode == CONFIRM && action >= INSERT_TILE)
      label(35, 101, "EXTERNAL TILEMAPS ARE NOT UPDATED", WHITE, PANEL);
  }
  button(36, 153, 84, mode == CONFIRM ? "YES [Y]" : "OK [ENTER]", 1);
  if (mode != HELP && mode != NOTICE)
    button(191, 153, 88, "CANCEL [ESC]", 0);
}
void paint(byte changes) {
  if (mode == BROWSER) {
    browser();
    return;
  }
  if (mode == EXACT) {
    exact();
    return;
  }
  if (changes == FULL)
    workspace();
  else {
    if (changes & TOOLS)
      tools();
    if (changes & (MOVE | CELLS)) {
      byte before = last;
      canvas(changes & MOVE ? MOVE : 0);
      if (!(changes & STATUS)) {
        if ((before & 15) != (pos & 15))
          number(201, 193, pos & 15, WHITE, PANEL);
        if ((before >> 4) != (pos >> 4))
          number(232, 193, pos >> 4, WHITE, PANEL);
      }
    }
    if (changes & SWATCH)
      swatches();
    if (changes & STRIP)
      strip();
    if (changes & STATUS)
      paint_status();
  }
  if (mode != EDIT)
    dialog();
}
