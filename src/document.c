#include "zse.h"
word rgb[256], tile, count, colors;
byte pixels[256], depth, bank, dirty;
char filename[PATH_MAX], palname[PATH_MAX];
static byte pages[4], logpage, haslog;
byte allocated;

word tile_limit(byte bits) { return bits == 4 ? 512 : 256; }
// Compute from the last tile index so the 65536-byte case never wraps.
static byte banks_for(word total, byte bits) { return 1 + ((total - 1) >> (bits == 4 ? 7 : 6)); }
static byte packed[256], clip[256], clipdepth;
static const word defaults[16] = {0,      0xffff, 0x18e5, 0x426a, 0xa535, 0xfacb, 0xfcc6, 0xff2d,
                                  0x9f49, 0x3570, 0x477f, 0x2c3c, 0x71fa, 0xd3bb, 0xf551, 0x91c7};

static void free_pages(byte *p, byte n) {
  while (n)
    pfree(p[--n]);
}
void release_doc(void) {
  free_pages(pages, allocated);
  allocated = 0;
  if (haslog)
    pfree(logpage);
  haslog = 0;
}
// Pixel and palette edits swap values. Structural edits replay an insertion,
// deletion or adjacent swap, keeping at most one packed tile in the record.
typedef struct {
  byte op;
  word index, previous;
  byte data[256];
} Record;
#define CAP 62
static Record record;
// 255 denotes a saved position no longer reachable after branching or eviction.
static byte first, used, cursor, saved;
static word offset(byte position) { return (word)((first + position) % CAP) * sizeof(Record); }
static void push_record(void) {
  if (saved > cursor)
    saved = 255;
  if (cursor == CAP) {
    if (saved != 255)
      saved = saved ? saved - 1 : 255;
    first = (first + 1) % CAP;
    cursor--;
  }

  transfer(logpage, offset(cursor), &record, sizeof(record), 1);
  used = ++cursor;
  dirty = 1;
}
void checkpoint(int index) {
  record.op = 0;
  record.index = index < 0 ? tile : 512 + index;
  if (index < 0)
    memcpy(record.data, pixels, 256);
  else {
    record.previous = colors;
    memcpy(record.data, rgb + index, 2);
  }
  push_record();
}
static byte apply_structure(byte forward);
byte history(byte redo) {
  if (redo ? cursor == used : !cursor)
    return NO_CHANGE;
  byte target = redo ? cursor + 1 : cursor - 1;
  word off = offset(redo ? cursor : target);
  transfer(logpage, off, &record, sizeof(record), 0);
  if (record.op) {
    if (!apply_structure(redo))
      return NO_PAGE;
  } else if (record.index < 512) {
    select_tile(record.index);
    memcpy(packed, pixels, 256);
    memcpy(pixels, record.data, 256);
    memcpy(record.data, packed, 256);
  } else {
    word i = record.index - 512, old = colors, value = rgb[i];
    colors = record.previous;
    memcpy(rgb + i, record.data, 2);
    record.previous = old;
    memcpy(record.data, &value, 2);
    if (depth == 4)
      bank = i >> 4;
  }
  if (!record.op)
    transfer(logpage, off, &record, sizeof(record), 1);
  cursor = target;
  dirty = cursor != saved;
  return record.index < 512 ? TILE_CHANGE : PALETTE_CHANGE;
}
static word bytes(byte bits) { return bits == 4 ? 128 : 256; }
static void raw_tile(word n, byte *buf, byte store) {
  word length = bytes(depth), address = n * length;
  transfer(pages[address >> 14], address & 16383, buf, length, store);
}
static void commit_tile(void) {
  if (depth == 8) {
    raw_tile(tile, pixels, 1);
    return;
  }
  for (word i = 0; i < 128; i++)
    packed[i] = (pixels[2 * i] << 4) | pixels[2 * i + 1];
  raw_tile(tile, packed, 1);
}
void read_tile(word n, byte *out) {
  if (n == tile) {
    memcpy(out, pixels, 256);
    return;
  }
  if (depth == 8) {
    raw_tile(n, out, 0);
    return;
  }
  raw_tile(n, packed, 0);
  for (word i = 0; i < 128; i++) {
    out[2 * i] = packed[i] >> 4;
    out[2 * i + 1] = packed[i] & 15;
  }
}
void select_tile(word n) {
  if (n == tile || n >= count)
    return;
  commit_tile();
  read_tile(n, pixels);
  tile = n;
}
// The editor caches one unpacked tile. Flush it before moving packed slots,
// then reload the selected slot even if its numeric index has not changed.
static void reload_tile(word n) {
  tile = 65535;
  read_tile(n, pixels);
  tile = n;
}
static void copy_slot(word from, word to) {
  raw_tile(from, packed, 0);
  raw_tile(to, packed, 1);
}
static byte apply_structure(byte forward) {
  word at = record.index, selected;
  byte swap = record.op == MOVE_LEFT || record.op == MOVE_RIGHT;
  byte grow = !swap && (forward != (record.op == REMOVE_TILE));
  if (grow) {
    if (count >= tile_limit(depth))
      return 0;
    if (banks_for(count + 1, depth) > allocated) {
      if (palloc(&pages[allocated]))
        return 0;
      allocated++;
    }
  }
  commit_tile();
  if (swap) {
    raw_tile(at, pixels, 0);
    copy_slot(record.previous, at);
    raw_tile(record.previous, pixels, 1);
    selected = at;
  } else if (grow) {
    for (word i = count; i > at; i--)
      copy_slot(i - 1, i);
    raw_tile(at, record.data, 1);
    count++;
    selected = at;
  } else {
    for (word i = at + 1; i < count; i++)
      copy_slot(i, i - 1);
    count--;
    if (banks_for(count, depth) < allocated && !pfree(pages[allocated - 1]))
      allocated--;
    selected = at < count ? at : count - 1;
  }
  reload_tile(forward ? selected : record.previous);
  return 1;
}
byte edit_tiles(byte op) {
  record.op = op;
  record.previous = tile;
  if (op == MOVE_LEFT || op == MOVE_RIGHT) {
    if ((op == MOVE_LEFT && !tile) || (op == MOVE_RIGHT && tile + 1 == count))
      return NO_CHANGE;
    record.index = op == MOVE_LEFT ? tile - 1 : tile + 1;
  } else if (op == REMOVE_TILE) {
    if (count == 1)
      return NO_CHANGE;
    record.index = tile;
  } else {
    if (count == tile_limit(depth))
      return NO_CHANGE;
    record.index = op == APPEND_TILE ? count : tile + 1;
  }
  if (op == REMOVE_TILE || op == DUPLICATE) {
    commit_tile();
    raw_tile(tile, record.data, 0);
  } else if (op == INSERT_TILE || op == APPEND_TILE)
    memset(record.data, 0, bytes(depth));
  if (!apply_structure(1))
    return NO_PAGE;
  push_record();
  return TILE_CHANGE;
}
// Split file transfers where ZealOS stops accepting a contiguous buffer.
static byte io(zos_dev_t f, void *buf, word length, byte store) {
  byte *p = buf;
  while (length) {
    word n = 16384 - ((word)p & 16383);
    if (n > length)
      n = length;
    word requested = n;
    if ((store ? write(f, p, &n) : read(f, p, &n)) || !n || n > requested)
      return 0;
    length -= n;
    p += n;
  }
  return 1;
}
word file_tiles(char *path, byte bits) {
  zos_stat_t st;
  if (stat(path, &st) || !st.s_size || st.s_size > 65536UL || ((word)st.s_size & (bytes(bits) - 1)))
    return 0;
  return st.s_size >> (bits == 4 ? 7 : 8);
}
static byte tiles_io(zos_dev_t f, byte *p, word total, byte bits, byte store) {
  word length = bytes(bits);
  for (word i = 0; i < total; i++) {
    word a = i * length;
    if (store)
      transfer(p[a >> 14], a & 16383, packed, length, 0);
    if (f >= 0 && !io(f, packed, length, store))
      return 0;
    if (!store)
      transfer(p[a >> 14], a & 16383, packed, length, 1);
  }
  return 1;
}
const char *load_doc(char *path, char *pal, byte bits, word tiles) {
  static word temp[256];
  byte next[4], n = 0, needed, err;
  word entries = bits == 4 ? 16 : 256;
  zos_dev_t f = -1;
  zos_stat_t st;
  if (*path)
    tiles = file_tiles(path, bits);
  if (!tiles || tiles > tile_limit(bits))
    return "CHECK ZTS SIZE AND DEPTH";
  needed = banks_for(tiles, bits);
  if (!haslog) {
    if (palloc(&logpage))
      return "NO RAM FOR HISTORY";
    haslog = 1;
  }
  while (n < needed) {
    if (palloc(next + n)) {
      free_pages(next, n);
      return "NOT ENOUGH RAM";
    }
    n++;
  }
  for (word i = 0; i < 256; i++)
    temp[i] = i < 16 ? defaults[i] : ((i & 224) << 8) | ((i & 28) << 6) | ((i & 3) * 10);
  if (*path) {
    f = open(path, O_RDONLY);
    if (f < 0)
      goto fail;
  }
  memset(packed, 0, 256);
  err = !tiles_io(f, next, tiles, bits, 0);
  if (f >= 0 && close(f))
    err = 1;
  if (err)
    goto fail;
  if (*pal) {
    err = stat(pal, &st);
    if (!err) {
      if (!st.s_size || st.s_size > 512 || (st.s_size & 1))
        goto fail;
      entries = st.s_size >> 1;
      f = open(pal, O_RDONLY);
      if (f < 0)
        goto fail;
      err = !io(f, temp, entries * 2, 0);
      if (close(f) || err)
        goto fail;
    } else if (err != ERR_NO_SUCH_ENTRY)
      goto fail;
  }
  free_pages(pages, allocated);
  memcpy(pages, next, n);
  allocated = n;
  memcpy(rgb, temp, 512);
  colors = entries;
  depth = bits;
  count = tiles;
  bank = dirty = first = cursor = used = saved = 0;
  strcpy(filename, path);
  strcpy(palname, pal);
  reload_tile(0);
  return 0;
fail:
  free_pages(next, n);
  return "READ ERROR - CHECK ZTS AND ZTP";
}
// ZealOS has no atomic two-file replace. Copy each existing destination
// before truncation. Never replace an earlier recovery file.
static byte backup(char *name, char *copy) {
  zos_stat_t st;
  byte e = stat(name, &st);
  if (e == ERR_NO_SUCH_ENTRY) {
    *copy = 0;
    return 1;
  }
  if (e || st.s_size > 65536UL)
    return 0;
  uint32_t left = st.s_size;
  strcpy(copy, name);
  copy[strlen(copy) - 3] = 'b';
  if (stat(copy, &st) != ERR_NO_SUCH_ENTRY)
    return 0;
  zos_dev_t in = open(name, O_RDONLY);
  if (in < 0)
    return 0;
  zos_dev_t out = open(copy, O_WRONLY | O_CREAT);
  if (out < 0) {
    close(in);
    return 0;
  }
  while (left) {
    word len = left > 256 ? 256 : left;
    if (!io(in, packed, len, 0) || !io(out, packed, len, 1))
      break;
    left -= len;
  }
  e = close(in);
  e |= close(out);
  if (e || left) {
    rm(copy);
    return 0;
  }
  return 1;
}
const char *save_doc(char *path, char *pal) {
  char ts[PATH_MAX], tp[PATH_MAX];
  zos_dev_t f;
  byte ok;
  commit_tile();
  saved = 255;
  dirty = 1;
  if (!backup(path, ts))
    return "CHECK SPACE OR EXISTING .BTS";
  if (!backup(pal, tp)) {
    if (*ts)
      rm(ts);
    return "CHECK SPACE OR EXISTING .BTP";
  }
  f = open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (f < 0) {
    if (*ts)
      rm(ts);
    if (*tp)
      rm(tp);
    return "CANNOT OPEN ZTS FOR WRITING";
  }
  ok = tiles_io(f, pages, count, depth, 1);
  if (close(f) || !ok)
    return "ZTS WRITE FAILED - CHECK .BTS";
  f = open(pal, O_WRONLY | O_CREAT | O_TRUNC);
  if (f < 0)
    return "ZTS SAVED - CANNOT OPEN ZTP";
  ok = io(f, rgb, colors * 2, 1);
  if (close(f) || !ok)
    return "ZTS SAVED - ZTP WRITE FAILED";
  strcpy(filename, path);
  strcpy(palname, pal);
  saved = cursor;
  dirty = 0;
  byte failed = 0;
  if (*ts)
    failed = rm(ts);
  if (*tp)
    failed |= rm(tp);
  return failed ? "SAVED - CHECK .BTS OR .BTP" : 0;
}
byte transform(byte op) {
  if (op == COPY) {
    memcpy(clip, pixels, 256);
    clipdepth = depth;
    return 1;
  }
  if (op == PASTE && clipdepth != depth)
    return 0;
  checkpoint(-1);
  memcpy(packed, pixels, 256);
  for (word i = 0; i < 256; i++) {
    if (op == PASTE)
      pixels[i] = clip[i];
    else if (op == CLEAR)
      pixels[i] = 0;
    else
      pixels[i] =
          packed[op == FLIPX ? i ^ 15 : op == FLIPY ? i ^ 240 : ((15 - (i & 15)) << 4) + (i >> 4)];
  }
  return 1;
}
void flood(byte start, byte color) {
  byte old = pixels[start];
  word head = 0, tail = 0;
  if (old == color)
    return;
  pixels[start] = color;
  packed[tail++] = start;
  while (head < tail) {
    byte p = packed[head++];
    for (byte d = 0; d < 4; d++) {
      if ((d == 0 && !(p & 15)) || (d == 1 && (p & 15) == 15) || (d == 2 && p < 16) ||
          (d == 3 && p >= 240))
        continue;
      byte q = p + (d == 0 ? -1 : d == 1 ? 1 : d == 2 ? -16 : 16);
      if (pixels[q] == old) {
        pixels[q] = color;
        packed[tail++] = q;
      }
    }
  }
}
