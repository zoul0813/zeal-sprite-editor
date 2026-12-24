#include "zse.h"
static const char *const names[] = {
    "PENCIL", "ERASER",    "FILL",   "PICK",      "LINE",       "RECT",    "FLIP X", "FLIP Y",
    "ROTATE", "CLEAR",     "COPY",   "PASTE",     "UNDO",       "REDO",    "NEW",    "OPEN",
    "SAVE",   "SAVE AS",   "QUIT",   "TILES",     "COLOR",      "PREVIEW", "GRID",   "HELP",
    "INSERT", "DUPLICATE", "REMOVE", "MOVE LEFT", "MOVE RIGHT", "APPEND"};
static const char *const menus[MENU_COUNT] = {"FILE", "EDIT", "TOOLS", "TILES", "PALETTE", "HELP"};
const byte menu_start[MENU_COUNT + 1] = {0, 5, 11, 20, 26, 28, 29};
const byte actions[] = {
    NEW,         OPEN,      SAVE,        AS,        QUIT,       UNDO,   REDO,  COPY,  PASTE, CLEAR,
    GRID,        PEN,       ERASE,       FILL,      PICK,       LINE,   RECT,  FLIPX, FLIPY, ROTATE,
    INSERT_TILE, DUPLICATE, REMOVE_TILE, MOVE_LEFT, MOVE_RIGHT, BROWSE, COLOR, VIEW,  GUIDE};
static void frame(word x, byte y, word w, byte h, byte c) {
  box(x, y, w, 1, c);
  box(x, y + h - 1, w, 1, c);
  box(x, y, 1, h, c);
  box(x + w - 1, y, 1, h, c);
}
static void button(word x, byte y, word w, const char *text, byte active) {
  byte bg = active ? MINT : EDGE;
  box(x, y, w, 12, bg);
  box(x, y, w, 1, active ? WHITE : PANEL);
  label(x + 3, y + 3, text, active ? BG : WHITE, bg);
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
  if (anchored)
    frame(24 + (anchor & 15) * 10, 12 + (anchor >> 4) * 10, 9, 9, GOLD);
  if (!focus) {
    word x = 24 + (pos & 15) * 10;
    byte y = 12 + (pos >> 4) * 10;
    frame(x, y, 9, 9, BG);
    frame(x + 1, y + 1, 7, 7, WHITE);
  }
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
  byte size = depth == 4 ? 15 : 7;
  word x = depth == 4 ? 192 + 16 * (i & 7) : 188 + 8 * (i & 15);
  byte y = depth == 4 ? 86 + 17 * (i >> 3) : 64 + 6 * (i >> 4);
  byte h = depth == 4 ? 15 : 5;

  box(x, y, size, h, i ? display[index_of(i)] : EDGE);
  if (!i) {
    box(x, y, size >> 1, h >> 1, PANEL);
    box(x + (size >> 1), y + (h >> 1), size - (size >> 1), h - (h >> 1), PANEL);
  }
  if (i == ink) {
    frame(x, y, size, h, focus ? GOLD : WHITE);
    frame(x + 1, y + 1, size - 2, h - 2, BG);
  }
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
  box(0, 172, 320, 20, BG);
  button(1, 176, 16, "<", 0);
  button(303, 176, 16, ">", 0);
  for (byte i = 0; i < STRIP_SIZE && i + start < count; i++) {
    word x = 22 + i * 20;
    if (start + i == tile)
      frame(x - 2, 172, 20, 20, MINT);
    thumbnail(start + i, x, 174);
  }
  if (count <= start + STRIP_SIZE && count < tile_limit(depth))
    button(21 + 20 * (count - start), 176, 17, "+", 1);
}
static void status(void) {
  char shortname[14];
  const char *s = filename;
  for (const char *p = filename; *p; p++)
    if (*p == '/')
      s = p + 1;
  strncpy(shortname, *s ? s : "UNTITLED", 13);
  shortname[13] = 0;
  box(0, 192, 320, 8, PANEL);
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
static void workspace(void) {
  box(0, 0, 320, 200, BG);
  box(0, 0, 320, 11, PANEL);
  label(4, 2, "ZSE", MINT, PANEL);
  for (byte i = 0; i < MENU_COUNT; i++)
    label(MENU_LEFT + i * MENU_WIDTH, 2, menus[i], WHITE, PANEL);
  label(282, 2, depth == 4 ? "4 BPP" : "8 BPP", GOLD, PANEL);
  box(184, 12, 136, 52, PANEL);
  label(204, 17, "1X", MINT, PANEL);
  label(204, 52, "3X >", MINT, PANEL);
  frame(201, 29, 18, 18, BG);
  frame(245, 13, 50, 50, BG);
  tools();
  swatches();
  strip();
  canvas(1);
  status();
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
    if (start + i == browse)
      frame(x - 2, y - 2, 20, 20, MINT);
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
void path_field(byte i) {
  const char *s = i ? pal : path;
  word len = strlen(s);
  byte y = 51 + 36 * i;
  box(36, y + 12, 248, 13, BG);
  label(39, y + 15, len > 39 ? s + len - 39 : s, WHITE, BG);
  if (i == field)
    box(39 + (len > 39 ? 39 : len) * 6, y + 15, 1, 7, MINT);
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
    box(64, y, 192, 8, BG);
    box(64, y, 1 + v * (i == 1 ? 3 : 6), 8, i == channel ? GOLD : MINT);
    number(264, y, v, WHITE, PANEL);
  }
}
static void dialog(void) {
  box(26, 25, 272, 154, BG);
  box(24, 23, 272, 154, PANEL);
  frame(24, 23, 272, 154, MINT);
  label(35, 32,
        mode == HELP ? "KEYS" : mode == RGB ? "RGB565" : mode == NOTICE ? "ZSE" : names[action],
        MINT, PANEL);
  if (mode == HELP) {
    for (byte i = 0; i < sizeof(help) / sizeof(help[0]); i++)
      label(35, 44 + i * 9, help[i], WHITE, PANEL);
  } else if (mode == RGB) {
    color_controls();
    label(40, 134, "ARROWS ADJUST    ENTER APPLY", WHITE, PANEL);
  } else if (mode == PATH_INPUT) {
    for (byte i = 0; i < 2; i++) {
      byte y = 51 + 36 * i;
      label(36, y, i ? "ZTP  (BLANK FOR AUTO)" : "ZTS  (INCLUDE EXTENSION)",
            i == field ? GOLD : WHITE, PANEL);
      path_field(i);
    }
    label(36, 129, "TAB FIELD   CTRL-U CLEAR   ENTER OK", MINT, PANEL);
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
    if (changes & MOVE) {
      byte before = last;
      canvas(MOVE);
      if ((before & 15) != (pos & 15))
        number(201, 193, pos & 15, WHITE, PANEL);
      if ((before >> 4) != (pos >> 4))
        number(232, 193, pos >> 4, WHITE, PANEL);
    }
    if (changes & CELLS)
      canvas(0);
    if (changes & SWATCH)
      swatches();
    if (changes & STRIP)
      strip();
    if (changes & STATUS)
      status();
  }
  if (mode == MENU) {
    word x = MENU_LEFT + menu * MENU_WIDTH;
    for (byte i = menu_start[menu]; i < menu_start[menu + 1]; i++)
      button(x, 12 + 12 * (i - menu_start[menu]), 68, names[actions[i]], i == choice);
  } else if (mode != EDIT)
    dialog();
}
void pointer(word x, byte y, byte show) {
  static byte under[8][8];
  byte row[8], w = x > 312 ? 320 - x : 8;
  for (byte j = 0; j < 8 && y + j < 200; j++) {
    if (show) {
      span(x, y + j, under[j], w, 0);
      memcpy(row, under[j], w);
      for (byte i = 0; i < w && i <= j; i++)
        row[i] = (!i || i == j || j == 7) ? BG : WHITE;
      span(x, y + j, row, w, 1);
    } else
      span(x, y + j, under[j], w, 1);
  }
}
