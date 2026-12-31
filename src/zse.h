#pragma once
#include <stdint.h>
#include "zeal_ui.h"
#include "zeal_ui_form.h"
extern zui editor_ui;
#include <string.h>
#include <zos_sys.h>
#include <zos_vfs.h>
typedef uint8_t byte;
typedef uint16_t word;
void transfer(byte page, word offset, void *buf, word length, byte store);
void init_memory(void);
void begin_video(void);
void end_video(void);
void box(word x, byte y, word w, byte h, byte color);
void span(word x, byte y, byte *data, word w, byte store);
void video_clip(const zui_rect *area);
byte video_crop(zui_rect *area);
void label(word x, byte y, const char *s, byte ink, byte paper);
void number(word x, byte y, word n, byte ink, byte paper);
void palette(byte exact);
extern word rgb[256];
extern byte display[256];
enum { BG = 250, PANEL, EDGE, WHITE, MINT, GOLD };
extern byte pixels[256], depth, bank, dirty;
extern word tile, count, colors;
word tile_limit(byte bits);
byte edit_tiles(byte op);
enum { NO_CHANGE, TILE_CHANGE, PALETTE_CHANGE, NO_PAGE };
extern char filename[PATH_MAX], palname[PATH_MAX];
void release_doc(void);
const char *load_doc(char *path, char *pal, byte bits, word tiles);
const char *save_doc(char *path, char *pal);
void read_tile(word n, byte *out);
void select_tile(word n);
void checkpoint(int index);
byte history(byte redo);
byte transform(byte op);
void flood(byte start, byte color);
word file_tiles(char *path, byte bits);
enum { PEN, ERASE, FILL, PICK, LINE, RECT, FLIPX, FLIPY, ROTATE, CLEAR, COPY, PASTE, UNDO, REDO };
enum { EDIT, MENU, BROWSER, EXACT, HELP, RGB, PATH_INPUT, FORMAT, CONFIRM, NOTICE };
enum {
  NEW = 14,
  OPEN,
  SAVE,
  AS,
  QUIT,
  BROWSE,
  COLOR,
  VIEW,
  GRID,
  GUIDE,
  INSERT_TILE,
  DUPLICATE,
  REMOVE_TILE,
  MOVE_LEFT,
  MOVE_RIGHT,
  APPEND_TILE
};
enum { STRIP_SIZE = 13 };
#define STRIP_START ((tile / STRIP_SIZE) * STRIP_SIZE)
extern byte pos, ink, tool, focus, mode, grid, anchor, anchored, action, bits,
    channel;
extern word candidate, draft, browse;
extern const char *message;
extern char path[PATH_MAX], pal[PATH_MAX];
extern const zui_dropdown_bar editor_menu;
enum { CELLS = 1, TOOLS = 2, SWATCH = 4, STRIP = 8, STATUS = 16, MOVE = 32, FULL = 255 };
void paint(byte changes);
void paint_status(void);
void restore_dialog(void);
void cursor_transfer(void *, word x, word y, byte w, byte h, byte *data, byte store);

void highlight(byte before);
void move_browser(word before);
extern zui_form path_form;
extern zui_form_state path_state;
void path_form_begin(void);
void path_form_message(const char *message);
void format_controls(void);
void color_controls(void);
void preview_color(word value);
