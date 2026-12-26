#include "zse.h"
#include <zos_keyboard.h>
#include <zos_mouse.h>
byte pos, ink = 1, tool, focus, mode, grid = 1, anchor, anchored, menu, choice, action, field, bits,
          channel;
word candidate, draft, browse;
const char *message;
char path[PATH_MAX], pal[PATH_MAX];
static byte running = 1, shift, ctrl, stroke, held, prevpos, confirm_save;
static zos_dev_t mouse;
static word mx = 160;
static byte my = 100, buttons, visible;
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
  field = 0;
  if (action == NEW) {
    candidate = 1;
    mode = FORMAT;
  } else {
    path[0] = pal[0] = 0;
    mode = PATH_INPUT;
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
  if (error)
    notice(error);
  else if (mode == EDIT)
    paint(STATUS);
  else
    back();
}
static void paths_ready(void) {
  zos_stat_t st;
  if (!ending(path, 's')) {
    notice("USE A .ZTS FILE NAME");
    return;
  }
  if (!*pal) {
    word i = strlen(path) - 1;
    strcpy(pal, path);
    pal[i] = path[i] == 'S' ? 'P' : 'p';
  }
  if (!ending(pal, 'p')) {
    notice("USE A .ZTP FILE NAME");
    return;
  }
  if (action == OPEN) {
    mode = FORMAT;
    bits = (!stat(pal, &st) && st.s_size > 32) ? 8 : 4;
    update_count();
    if (!candidate) {
      bits = 4;
      update_count();
    }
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
  stroke = held = anchored = 0;
  if (focus) {
    focus = 0;
    highlight(ink);
    paint(CELLS);
  }
  if (mode == MENU)
    back();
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
  if (simple) {
    paint(MOVE);
    label(82, 193, "*", GOLD, PANEL);
  } else
    paint(CELLS | STATUS);
}
static void change_rgb(int delta) {
  byte s = channel == 0 ? 11 : channel == 1 ? 5 : 0;
  word mask = channel == 1 ? 63 : 31;
  int v = ((draft >> s) & mask) + delta;
  if (v >= 0 && v <= mask)
    draft = (draft & ~(mask << s)) | ((word)v << s);
  color_controls();
}
static void menu_at(byte m) {
  byte repaint = mode == MENU;
  menu = m;
  choice = menu_start[m];
  mode = MENU;
  paint(repaint ? FULL : 0);
}
static void modal(byte k, int dx, int dy) {
  byte enter = k == '\n';
  if (k == KB_ESC || mode == EXACT || mode == HELP || mode == NOTICE) {
    back();
    return;
  }
  if (mode == MENU) {
    if (enter) {
      run(actions[choice]);
      return;
    }
    if (dx) {
      menu_at((menu + MENU_COUNT + dx) % MENU_COUNT);
      return;
    }
    if (dy) {
      if (choice + dy < menu_start[menu])
        choice = menu_start[menu + 1] - 1;
      else if (choice + dy >= menu_start[menu + 1])
        choice = menu_start[menu];
      else
        choice += dy;
      paint(0);
    }
    return;
  }
  if (mode == CONFIRM) {
    if (k == 'y') {
      if (action >= INSERT_TILE)
        tile_result(edit_tiles(action));
      else if (confirm_save)
        save();
      else
        start_file();
    } else if (k == 'n')
      back();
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
  if (mode == PATH_INPUT) {
    char *s = field ? pal : path;
    word n = strlen(s);
    if (enter) {
      paths_ready();
      return;
    }
    if (k == '\t' || dy) {
      field ^= 1;
      paint(0);
      return;
    } else if (k == 'u' && ctrl)
      s[0] = 0;
    else if (k == '\b') {
      if (n)
        s[n - 1] = 0;
    } else if (k >= 32 && k < 127 && n < PATH_MAX - 1) {
      if (shift) {
        if (k >= 'a' && k <= 'z')
          k -= 32;
        else if (k == ';')
          k = ':';
        else if (k == '-')
          k = '_';
      }
      s[n] = k;
      s[n + 1] = 0;
    }
    path_field(field);
  }
}
static void key(byte k) {
  int dx = (k == KB_RIGHT_ARROW) - (k == KB_LEFT_ARROW),
      dy = (k == KB_DOWN_ARROW) - (k == KB_UP_ARROW);
  if (mode != EDIT) {
    modal(k, dx, dy);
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
    if (held)
      draw(held == 2);
    else if (anchored)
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
  if (ctrl && k == 'y') {
    run(REDO);
    return;
  }
  static const byte keys[] = {'p',   'e',       'f', 'i',   'l',   'r',   'x', 'y',
                              't',   KB_DELETE, 'c', 'v',   'u',   'j',   'n', 'o',
                              KB_F2, 'a',       'q', KB_F3, KB_F4, KB_F5, 'g', KB_F1};
  if (ctrl && k == 'z')
    k = 'u';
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
    word x = MENU_LEFT + menu * MENU_WIDTH;
    if (!down)
      return;
    word y = editor_ui.layout->header.y + editor_ui.layout->header.h + 1;
    if (mx >= x && mx < x + 68 && my >= y) {
      byte n = menu_start[menu] + (my - y) / ZUI_MENU_ROW_HEIGHT;
      if (n < menu_start[menu + 1]) {
        run(actions[n]);
        return;
      }
    }
    back();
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
      back();
      return;
    }
    if (my >= 153 && my < 165) {
      if (mx >= 191)
        back();
      else if (mx >= 36 && mx < 120)
        key(mode == CONFIRM ? 'y' : '\n');
      return;
    }
    if (mode == PATH_INPUT) {
      field = my >= 84;
      paint(0);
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
  if (my < 12 && mx >= MENU_LEFT && mx < MENU_LEFT + MENU_COUNT * MENU_WIDTH) {
    menu_at((mx - MENU_LEFT) / MENU_WIDTH);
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
static int clamp(int n, int max) { return n < 0 ? 0 : n > max ? max : n; }
void poll(void) {
  static byte release;
  byte keys[16];
  word n = sizeof(keys);
  if (!read(DEV_STDIN, keys, &n)) {
    for (byte i = 0; i < n; i++) {
      byte k = keys[i];
      if (k == KB_RELEASED) {
        release = 1;
        continue;
      }
      if (k == KB_LEFT_CTRL || k == KB_RIGHT_CTRL)
        ctrl = !release;
      else if (k == KB_LEFT_SHIFT || k == KB_RIGHT_SHIFT)
        shift = !release;
      else if (release) {
        if (k == ' ' || k == '\b')
          held = stroke = 0;
      } else {
        if (visible) {
          pointer(mx, my, 0);
          visible = 0;
        }
        key(k);
      }
      release = 0;
    }
  }
  if (mouse >= 0) {
    zos_mouse_state_t m;
    n = sizeof(m);
    if (read(mouse, &m, &n) || n != sizeof(m)) {
      close(mouse);
      mouse = -1;
      buttons = stroke = 0;
      if (visible) {
        pointer(mx, my, 0);
        visible = 0;
      }
      return;
    }
    byte b = m.buttons.raw & 3;
    if (!m.x_axis && !m.y_axis && buttons == b)
      return;
    if (visible)
      pointer(mx, my, 0);
    mx = clamp(mx + m.x_axis, 319);
    my = clamp(my + m.y_axis, 199);
    byte down = b && !buttons;
    buttons = b;
    if (b)
      click(down);
    else if (!held)
      stroke = 0;
    visible = mode != EXACT;
    if (visible)
      pointer(mx, my, 1);
  }
}
int main(int argc, char **argv) {
  if (ioctl(DEV_STDIN, KB_CMD_SET_MODE, (void *)(KB_MODE_RAW | KB_READ_NON_BLOCK)))
    return 1;
  mouse = open(MOUSE_DEVICE_NAME, O_RDONLY);
  init_memory();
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
  if (mouse >= 0)
    close(mouse);
  ioctl(DEV_STDIN, KB_CMD_SET_MODE, (void *)KB_MODE_COOKED);
  if (!err)
    end_video();
  return err != 0;
}
