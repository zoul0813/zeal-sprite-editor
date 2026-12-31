#include "zse.h"
#include <zos_keyboard.h>
#include <zvb_hardware.h>
#include "zeal_ui_mouse.h"
byte pos, ink = 1, tool, focus, mode, grid = 1, anchor, anchored, action, bits,
          channel;
word candidate, draft, browse;
const char *message;
char path[PATH_MAX], pal[PATH_MAX];
static byte running = 1, shift, ctrl, stroke, held, prevpos, confirm_save;
static zui_mouse mouse;
static byte path_dirty, path_painted, path_submit, caps_lock, caps_down;
static byte path_warning;
#define mx mouse.x
#define my mouse.y
#define buttons mouse.buttons
static byte absolute_ink(void) { return depth == 4 ? bank * 16 + ink : ink; }
static void notice(const char *s) {
  message = s;
  mode = NOTICE;
  paint(0);
}
static void back(void) {
  if (mode == EXACT || mode == RGB)
    palette(0);
  mode = EDIT;
  paint(FULL);
}
static void dismiss(void) {
  mode = EDIT;
  restore_dialog();
}
static void loaded(const char *error) {
  if (error) {
    notice(error);
    return;
  }
  pos = tool = focus = anchored = 0;
  ink = 1;
  palette(0);
  back();
}
static void update_count(void) {
  word max = tile_limit(bits);
  if (action == OPEN)
    candidate = file_tiles(path, bits);
  else if (candidate > max)
    candidate = max;
}
static void start_file(void) {
  if (action == QUIT) {
    running = 0;
    return;
  }
  bits = depth;
  if (action == NEW) {
    candidate = 1;
    mode = FORMAT;
  } else {
    path[0] = pal[0] = 0;
    mode = PATH_INPUT;
    path_warning = path_dirty = path_painted = path_submit = shift = 0;
    path_form_begin();
  }
  paint(0);
}
static byte ending(char *s, char c) {
  word n = strlen(s);
  return n > 4 && s[n - 4] == '.' && (s[n - 3] | 32) == 'z' && (s[n - 2] | 32) == 't' &&
         (s[n - 1] | 32) == c;
}
static void save(void) {
  const char *error = save_doc(path, pal);
  if (error) {
    if (!dirty) paint_status();
    notice(error);
  } else if (mode == EDIT)
    paint(STATUS);
  else
    back();
}
static void path_error(const char *error) {
  if (mode == PATH_INPUT) {
    path_warning = 1;
    path_form_message(error);
  } else
    notice(error);
}
static void paths_ready(void) {
  zos_stat_t st;
  byte auto_palette = !*pal;
  if (!ending(path, 's')) {
    path_error("USE A .ZTS FILE NAME");
    return;
  }
  if (auto_palette) {
    word i = strlen(path) - 1;
    strcpy(pal, path);
    pal[i] = path[i] == 'S' ? 'P' : 'p';
  }
  if (!ending(pal, 'p')) {
    path_error("USE A .ZTP FILE NAME");
    return;
  }
  if (action == OPEN) {
    bits = (!stat(pal, &st) && st.s_size > 32) ? 8 : 4;
    update_count();
    if (!candidate) {
      bits = 4;
      update_count();
    }
    if (!candidate) {
      if (auto_palette) *pal = 0;
      path_error("INVALID SIZE OR MISSING FILE");
      return;
    }
    mode = FORMAT;
    paint(0);
    return;
  }
  if (stat(path, &st) != ERR_NO_SUCH_ENTRY || stat(pal, &st) != ERR_NO_SUCH_ENTRY) {
    message = "OVERWRITE EXISTING FILES?";
    mode = CONFIRM;
    confirm_save = 1;
    paint(0);
  } else
    save();
}
static void go_tile(word n) {
  if (n >= count)
    return;
  stroke = held = 0;
  select_tile(n);
  anchored = 0;
  if (mode == BROWSER)
    back();
  else
    paint(CELLS | STRIP | STATUS);
}
static void select_color(byte n) {
  byte before = ink;
  ink = n & (depth == 4 ? 15 : 255);
  highlight(before);
}
static void change_bank(byte n) {
  if (depth == 4) {
    bank = n & 15;
    paint(FULL);
  }
}
static void tile_result(byte result) {
  if (result == NO_PAGE) {
    notice("NOT ENOUGH RAM FOR ANOTHER TILE");
    return;
  }
  if (result == PALETTE_CHANGE)
    palette(0);
  if (mode == CONFIRM)
    back();
  else if (result == PALETTE_CHANGE)
    paint(FULL);
  else if (result == TILE_CHANGE)
    paint(CELLS | STATUS | STRIP);
}
static void tile_command(byte op) {
  if (op == REMOVE_TILE && count == 1) {
    notice("KEEP ONE TILE - DEL CLEARS IT");
    return;
  }
  if ((op == INSERT_TILE || op == APPEND_TILE || op == DUPLICATE) && count == tile_limit(depth)) {
    notice("TILESET FULL - 64 KB LIMIT");
    return;
  }
  if ((op == MOVE_LEFT && !tile) || (op == MOVE_RIGHT && tile + 1 == count))
    return;
  if (op == REMOVE_TILE || op == MOVE_LEFT || op == MOVE_RIGHT ||
      ((op == INSERT_TILE || op == DUPLICATE) && tile + 1 < count)) {
    message =
        op == REMOVE_TILE ? "REMOVE TILE AND SHIFT LATER TILES?" : "CHANGE EXISTING TILE INDICES?";
    mode = CONFIRM;
    paint(0);
    return;
  }
  tile_result(edit_tiles(op));
}
static void run(byte a) {
  byte repaint = anchored || focus;
  stroke = held = anchored = 0;
  if (focus) {
    focus = 0;
    highlight(ink);
  }
  if (repaint)
    paint(CELLS);
  action = a;
  if (a <= RECT) {
    tool = a;
    paint(TOOLS | STATUS | CELLS);
    highlight(ink);
    return;
  }
  if (a <= PASTE) {
    if (!transform(a)) {
      notice("COPY A TILE AT THIS DEPTH FIRST");
      return;
    }
    paint(CELLS | STATUS);
    return;
  }
  if (a <= REDO) {
    tile_result(history(a == REDO));
    return;
  }
  if (a >= INSERT_TILE) {
    tile_command(a);
    return;
  }
  if (a == SAVE && *filename) {
    strcpy(path, filename);
    strcpy(pal, palname);
    save();
    return;
  }
  if (a <= QUIT) {
    if (dirty && (a == NEW || a == OPEN || a == QUIT)) {
      mode = CONFIRM;
      message = "DISCARD UNSAVED CHANGES?";
      confirm_save = 0;
      paint(0);
    } else
      start_file();
    return;
  }
  if (a == GRID) {
    grid = !grid;
    paint(FULL);
    return;
  }
  if (a == BROWSE) {
    browse = tile;
    mode = BROWSER;
  }
  if (a == VIEW)
    mode = EXACT;
  if (a == GUIDE)
    mode = HELP;
  if (a == COLOR) {
    draft = rgb[absolute_ink()];
    channel = 0;
    mode = RGB;
  }
  paint(0);
}
static void line(byte a, byte b, byte color) {
  int x = a & 15, y = a >> 4, u = b & 15, v = b >> 4;
  int sx = x < u ? 1 : -1, sy = y < v ? 1 : -1;
  int dx = (u - x) * sx, dy = (y - v) * sy, e = dx + dy;
  for (;;) {
    pixels[y * 16 + x] = color;
    if (x == u && y == v)
      return;
    int t = e * 2;
    if (t >= dy) {
      e += dy;
      x += sx;
    }
    if (t <= dx) {
      e += dx;
      y += sy;
    }
  }
}
static void draw(byte erase) {
  byte t = erase ? ERASE : tool, c = erase || t == ERASE ? 0 : ink;
  if (t == PICK) {
    select_color(pixels[pos]);
    paint(MOVE);
    return;
  }
  if (t >= LINE && !anchored) {
    anchor = pos;
    anchored = 1;
    paint(CELLS);
    return;
  }
  if (!stroke) {
    checkpoint(-1);
    prevpos = pos;
  }
  if (t == FILL)
    flood(pos, c);
  else if (t == RECT) {
    byte p = (anchor & 240) | (pos & 15), q = (pos & 240) | (anchor & 15);
    line(anchor, p, c);
    line(anchor, q, c);
    line(pos, p, c);
    line(pos, q, c);
  } else
    line(t == LINE ? anchor : prevpos, pos, c);
  stroke = t == PEN || t == ERASE;
  byte simple = stroke && !anchored && (!buttons || prevpos == pos);
  prevpos = pos;
  anchored = 0;
  paint(simple ? MOVE : CELLS);
  label(82, 193, "*", GOLD, PANEL);
}
static void change_rgb(int delta) {
  byte s = channel == 0 ? 11 : channel == 1 ? 5 : 0;
  word mask = channel == 1 ? 63 : 31;
  int v = ((draft >> s) & mask) + delta;
  if (v >= 0 && v <= mask)
    draft = (draft & ~(mask << s)) | ((word)v << s);
  color_controls();
}
static zui_dropdown dropdown;
static void menu_at(byte tab) {
  mode = MENU;
  zui_dropdown_open(&editor_menu, &dropdown, tab);
}
static void menu_result(byte result) {
  if (result == ZUI_MENU_OPEN)
    return;
  mode = EDIT;
  if (result != ZUI_MENU_CLOSED)
    run(result);
}
static void modal(byte k, int dx, int dy) {
  byte enter = k == '\n';
  if (mode == MENU) {
    if (k == KB_ESC || k == KB_F10)
      menu_result(zui_dropdown_key(&editor_menu, &dropdown, ZUI_MENU_CANCEL));
    else if (dx || dy || enter)
      menu_result(zui_dropdown_key(&editor_menu, &dropdown, enter ? ZUI_MENU_ACCEPT :
          dx < 0 ? ZUI_MENU_LEFT : dx > 0 ? ZUI_MENU_RIGHT : dy < 0 ? ZUI_MENU_UP : ZUI_MENU_DOWN));
    return;
  }
  if (k == KB_ESC || mode == EXACT || mode == HELP || mode == NOTICE) {
    if (mode == BROWSER || mode == EXACT || mode == RGB)
      back();
    else
      dismiss();
    return;
  }
  if (mode == BROWSER) {
    if (enter) {
      go_tile(browse);
      return;
    }
    int n = browse + dx + 16 * dy + (k == KB_PG_UP ? -128 : k == KB_PG_DOWN ? 128 : 0);
    if (n >= 0 && n < count && n != browse) {
      word before = browse;
      browse = n;
      move_browser(before);
    } else if (k == KB_PG_DOWN && n >= count) {
      browse = count - 1;
      paint(0);
    }
    return;
  }
  if (mode == RGB) {
    if (enter) {
      word i = absolute_ink();
      if (draft != rgb[i] || i >= colors) {
        checkpoint(i);
        rgb[i] = draft;
        if (colors <= i)
          colors = i + 1;
      }
      back();
      return;
    }
    if (dy)
      channel = (channel + 3 + dy) % 3;
    change_rgb(dx);
    return;
  }
  if (mode == FORMAT) {
    if (enter) {
      if (candidate)
        loaded(load_doc(action == NEW ? "" : path, action == NEW ? "" : pal, bits, candidate));
      else
        notice("INVALID SIZE OR MISSING FILE");
      return;
    }
    if (dx)
      bits = bits == 4 ? 8 : 4;
    if (action == NEW) {
      if (dy < 0)
        candidate++;
      if (dy > 0 && candidate > 1)
        candidate--;
      if (k == KB_PG_DOWN)
        candidate += 16;
      if (k == KB_PG_UP)
        candidate = candidate > 16 ? candidate - 16 : 1;
    }
    update_count();
    format_controls();
    return;
  }
  if (mode == CONFIRM) {
    if (k == 'n')
      dismiss();
    else if (k == 'y') {
      if (action >= INSERT_TILE)
        tile_result(edit_tiles(action));
      else if (confirm_save)
        save();
      else
        start_file();
    }
    return;
  }
  if (mode == PATH_INPUT) {
    byte event, result;
    if (path_submit) return;
    if (enter) event = ZUI_FORM_ENTER;
    else if (k == '\t' || dy) event = dy < 0 || (k == '\t' && shift) ? ZUI_FORM_PREV : ZUI_FORM_NEXT;
    else if (k == KB_DELETE || (k == 'u' && ctrl)) event = ZUI_FORM_CLEAR;
    else if (k == '\b') event = ZUI_FORM_BACKSPACE;
    else {
      if (ctrl) return;
      event = ZUI_FORM_TYPE;
      if (k >= 'a' && k <= 'z' && (!!shift != caps_lock)) k -= 'a' - 'A';
      else if (shift && k == ';') k = ':';
      else if (shift && k == '-') k = '_';
    }
    result = zui_form_key(&path_form, &path_state, event, k);
    if (result == ZUI_FORM_ACCEPT) path_submit = 1;
    else if (result == ZUI_FORM_FIELD_CHANGED) path_dirty |= 1 << path_state.focus;
  }
}
static void key(byte k) {
  int dx = (k == KB_RIGHT_ARROW) - (k == KB_LEFT_ARROW),
      dy = (k == KB_DOWN_ARROW) - (k == KB_UP_ARROW);
  if (mode != EDIT) {
    modal(k, dx, dy);
    return;
  }
  if (ctrl) {
    if (k == 'z') run(UNDO);
    else if (k == 'y') run(REDO);
    else if (k == 'c') run(COPY);
    else if (k == 'v') run(PASTE);
    return;
  }
  if (k == KB_INSERT || k == 'd' || (shift && k == KB_DELETE)) {
    run(k == KB_INSERT ? INSERT_TILE : k == 'd' ? DUPLICATE : REMOVE_TILE);
    return;
  }
  if (shift && dx && !focus) {
    run(dx < 0 ? MOVE_LEFT : MOVE_RIGHT);
    return;
  }
  if (k == KB_ESC) {
    anchored = focus = stroke = held = 0;
    paint(CELLS | SWATCH);
    return;
  }
  if (k == '\t') {
    focus ^= 1;
    paint(CELLS | SWATCH);
    return;
  }
  if (dx || dy) {
    if (focus) {
      select_color(ink + dx + dy * (depth == 4 ? 8 : 16));
      return;
    }
    pos = ((pos + dx) & 15) | ((pos + dy * 16) & 240);
    if (held) {
      // Keyboard steps paint one cell, including when the cursor wraps.
      prevpos = pos;
      draw(held == 2);
    } else if (anchored)
      paint(CELLS | STATUS);
    else
      paint(MOVE);
    return;
  }
  if (k == ' ' || k == '\b') {
    if (focus) {
      focus = 0;
      paint(CELLS | SWATCH);
      return;
    }
    if (!held) {
      held = k == ' ' ? 1 : 2;
      draw(held == 2);
      if (!stroke)
        held = 0;
    }
    return;
  }
  if (k == '[' || k == ']') {
    select_color(ink + (k == '[' ? -1 : 1));
    return;
  }
  if (k == '-' || k == '=') {
    change_bank(bank + (k == '-' ? -1 : 1));
    return;
  }
  if (k == KB_HOME || k == KB_END) {
    go_tile(k == KB_HOME ? 0 : count - 1);
    return;
  }
  if (k == KB_PG_UP || k == KB_PG_DOWN) {
    go_tile(tile + (k == KB_PG_UP ? -1 : 1));
    return;
  }
  if (focus && k == '\n') {
    focus = 0;
    paint(CELLS | SWATCH);
    return;
  }
  if (k == KB_F10) {
    menu_at(0);
    return;
  }
  static const byte keys[] = {'p',   'e',       'f', 'i',   'l',   'r',   'x', 'y',
                              't',   KB_DELETE, 'c', 'v',   'u',   'j',   'n', 'o',
                              KB_F2, 'a',       'q', KB_F3, KB_F4, KB_F5, 'g', KB_F1};
  for (byte i = 0; i < sizeof(keys); i++)
    if (k == keys[i]) {
      run(i);
      return;
    }
}
static void click(byte down) {
  if (mode == EXACT) {
    if (down)
      back();
    return;
  }
  if (mode == MENU) {
    if (down)
      menu_result(zui_dropdown_click(&editor_menu, &dropdown, mx, my));
    return;
  }
  if (mode == BROWSER) {
    if (!down)
      return;
    if (my < 16)
      key(mx >= 284 ? KB_PG_DOWN : KB_PG_UP);
    else if (my >= 18 && my < 178)
      go_tile(browse / 128 * 128 + (my - 18) / 20 * 16 + mx / 20);
    else
      back();
    return;
  }
  if (mode != EDIT) {
    if (mode == RGB && my >= 50 && my < 120 && mx >= 64 && mx < 256) {
      channel = (my - 50) / 28;
      byte s = channel == 0 ? 11 : channel == 1 ? 5 : 0;
      change_rgb((mx - 64) / (channel == 1 ? 3 : 6) - ((draft >> s) & (channel == 1 ? 63 : 31)));
      return;
    }
    if (!down)
      return;
    if (mode == HELP || mode == NOTICE) {
      key(KB_ESC);
      return;
    }
    if (my >= 153 && my < 165) {
      if (mx >= 191)
        key(KB_ESC);
      else if (mx >= 36 && mx < 120)
        key(mode == CONFIRM ? 'y' : '\n');
      return;
    }
    if (mode == PATH_INPUT) {
      byte index = zui_form_field_at(&path_form, mx, my);
      if (index < path_form.count) path_state.focus = index;
    }
    if (mode == FORMAT) {
      if (my >= 54 && my < 66) {
        bits = mx < 144 ? 4 : 8;
        update_count();
        paint(0);
      }
      if (my >= 81 && my < 93)
        key(mx < 162 ? KB_DOWN_ARROW : KB_UP_ARROW);
    }
    return;
  }
  const zui_layout *layout = editor_ui.layout;
  if (zui_hit(layout->canvas, mx, my)) {
    byte p = (my - layout->canvas.y) / 10 * 16 + (mx - layout->canvas.x) / 10;
    if (down || stroke) {
      if (!down && p == pos)
        return;
      pos = p;
      if (focus) {
        focus = 0;
        highlight(ink);
      }
      draw(buttons & 2);
    }
    return;
  }
  if (!down)
    return;
  byte tab = zui_dropdown_tab_at(&editor_menu, mx, my);
  if (tab != ZUI_MENU_CLOSED) {
    menu_at(tab);
    return;
  }
  if (zui_hit(layout->strip, mx, my)) {
    if (mx < 20 || mx >= 300)
      key(mx < 20 ? KB_PG_UP : KB_PG_DOWN);
    else {
      word n = STRIP_START + (mx - 20) / 20;
      if (n == count && count < tile_limit(depth))
        run(APPEND_TILE);
      else if (n < STRIP_START + STRIP_SIZE)
        go_tile(n);
    }
    return;
  }
  if (zui_hit(layout->status, mx, my)) {
    if (mx >= 274)
      run(GUIDE);
    return;
  }
  if (my < 12)
    return;
  if (mx < 24) {
    byte t = (my - 12) / 16;
    run(t == 9 ? UNDO : t);
    return;
  }
  if (mx < 184)
    return;
  if (my < 64) {
    run(VIEW);
    return;
  }
  if (depth == 8) {
    if (my >= 160)
      run(COLOR);
    else if (mx >= 188 && mx < 316)
      select_color((my - 64) / 6 * 16 + (mx - 188) / 8);
  } else {
    if (my < 84 && mx >= 270)
      change_bank(bank + (mx < 292 ? -1 : 1));
    if (my >= 86 && my < 120 && mx >= 192)
      select_color((my - 86) / 17 * 8 + (mx - 192) / 16);
    if (my >= 140)
      run(mx < 248 ? COLOR : VIEW);
  }
}
static void flush_paths(byte input) {
  static byte quiet, was_blank;
  byte blank;
  if (mode != PATH_INPUT || !(path_submit || path_dirty || path_painted != path_state.focus)) return;
  blank = (zvb_ctrl_status & (1u << ZVB_CTRL_STATUS_VBLANK_BIT)) != 0;
  if (input) quiet = 0;
  else if (blank && !was_blank) ++quiet;
  was_blank = blank;
  if (quiet < (shift ? 4 : 2)) return;
  byte show = mouse.visible;
  zui_mouse_hide(&mouse);
  if (path_submit) {
    path_submit = 0;
    paths_ready();
    if (show && mode != EXACT) zui_mouse_show(&mouse);
    return;
  }
  if (path_warning && path_dirty) {
    path_form_message(0);
    path_warning = 0;
  }
  zui_form_draw_focus(&editor_ui, &path_form, &path_state, path_painted);
  if (path_painted != path_state.focus)
    path_dirty &= ~((1 << path_painted) | (1 << path_state.focus));
  path_painted = path_state.focus;
  for (byte i = 0; i < path_form.count; ++i)
    if (path_dirty & (1 << i)) zui_form_draw_field(&editor_ui, &path_form, &path_state, i);
  path_dirty = 0;
  if (show && mode != EXACT) zui_mouse_show(&mouse);
}

void poll(void) {
  static byte release, last, changed_mode;
  byte keys[64], input = 0;
  word n;
  do {
    n = sizeof keys;
    if (read(DEV_STDIN, keys, &n)) break;
    if (n) input = 1;
    for (byte i = 0; i < n && running; i++) {
      byte k = keys[i];
      if (k == KB_RELEASED) {
        release = 1;
        continue;
      }
      if (k == KB_NUMPAD_ENTER) k = '\n';
      if (k == KB_LEFT_CTRL || k == KB_RIGHT_CTRL)
        ctrl = !release;
      else if (k == KB_LEFT_SHIFT || k == KB_RIGHT_SHIFT) {
        byte mask = k == KB_LEFT_SHIFT ? 1 : 2;
        if (release) shift &= ~mask; else shift |= mask;
      } else if (k == KB_CAPS_LOCK) {
        if (!release && !caps_down) caps_lock ^= 1;
        caps_down = !release;
      } else if (release) {
        if (k == last) last = 0;
        if (k == ' ' || k == '\b') held = stroke = 0;
      } else if (k != last || (!changed_mode && ((mode != PATH_INPUT && k != '\n') || k == '\b'))) {
        byte before = mode;
        last = k;
        zui_mouse_hide(&mouse);
        if (mode == PATH_INPUT) {
          if (k == KB_NUMPAD_DOT) k = '.';
          else if (k >= KB_NUMPAD_0 && k <= KB_NUMPAD_9) k = '0' + k - KB_NUMPAD_0;
        }
        key(k);
        changed_mode = mode != before;
      }
      release = 0;
    }
  } while (n && running && mode == PATH_INPUT);
  flush_paths(input);
  byte before = buttons;
  if (zui_mouse_poll(&mouse)) {
    if (buttons)
      click(!before);
    else if (!held)
      stroke = 0;
    if (mode != EXACT)
      zui_mouse_show(&mouse);
  } else if (before && !buttons)
    stroke = 0;
}
int main(int argc, char **argv) {
  if (ioctl(DEV_STDIN, KB_CMD_SET_MODE, (void *)(KB_MODE_RAW | KB_READ_NON_BLOCK)))
    return 1;
  init_memory();
  zui_mouse_open(&mouse, &editor_ui, cursor_transfer);
  const char *err = load_doc("", "", 4, 1);
  if (err) {
    word len = strlen(err);
    write(DEV_STDOUT, err, &len);
  } else {
    begin_video();
    paint(FULL);
    if (argc && argv && *argv[0]) {
      action = OPEN;
      if (strlen(argv[0]) >= PATH_MAX || (argc > 1 && strlen(argv[1]) >= PATH_MAX))
        notice("PATH TOO LONG");
      else {
        strcpy(path, argv[0]);
        if (argc > 1)
          strcpy(pal, argv[1]);
        else {
          // The ZealOS CRT can deliver the entire command tail as argv[0].
          char *sep = strchr(path, ' ');
          if (sep) {
            *sep++ = 0;
            while (*sep == ' ')
              sep++;
            strcpy(pal, sep);
          }
        }
        paths_ready();
      }
    }
  }
  while (running)
    poll();
  release_doc();
  zui_mouse_close(&mouse);
  ioctl(DEV_STDIN, KB_CMD_SET_MODE, (void *)KB_MODE_COOKED);
  if (!err)
    end_video();
  return err != 0;
}
