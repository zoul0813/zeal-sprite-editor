#include "zse.h"
#include <zos_video.h>
#include <zvb_hardware.h>
#include <zvb_gfx.h>
static const __sfr __banked __at(0xf0) read_page;
static __sfr __at(0xf0) page0;
static byte os;
static word original[256];
static gfx_context gfx;
#define BITMAP (VID_MEM_TILESET_ADDR >> 14)
#define VIDEO (VID_MEM_PHYS_ADDR_START >> 14)
// Page zero normally contains the kernel. Never call an OS routine while mapped.
void transfer(byte page, word offset, void *buf, word length, byte store) {
  __asm__("di");
  page0 = page;
  if (store)
    memcpy((void *)offset, buf, length);
  else
    memcpy(buf, (void *)offset, length);
  page0 = os;
  __asm__("ei");
}
static word address(word x, byte y) { return (word)y * 320 + x; }
void span(word x, byte y, byte *data, word w, byte store) {
  word a = address(x, y), offset = a & 16383, first = 16384 - offset;
  byte page = BITMAP + (a >> 14);
  if (w > first) {
    transfer(page++, offset, data, first, store);
    offset = 0;
    data += first;
    w -= first;
  }
  transfer(page, offset, data, w, store);
}
void box(word x, byte y, word w, byte h, byte color) {
  word a = address(x, y);
  while (h--) {
    word offset = a & 16383, first = 16384 - offset;
    byte page = BITMAP + (a >> 14);
    __asm__("di");
    page0 = page;
    if (w > first) {
      memset((void *)offset, color, first);
      page0 = page + 1;
      memset((void *)0, color, w - first);
    } else
      memset((void *)offset, color, w);
    page0 = os;
    __asm__("ei");
    a += 320;
  }
}
static const word theme[] = {0x10c5, 0x21a9, 0x42ae, 0xef9e, 0x46f7, 0xfe67};
byte display[256];
void palette(byte exact) {
  word i;
  for (i = 0; i < 256; i++)
    display[i] = i;
  transfer(VIDEO, VID_MEM_PALETTE_OFFSET, rgb, 512, 1);
  if (exact)
    return;
  transfer(VIDEO, VID_MEM_PALETTE_OFFSET + BG * 2, (void *)theme, sizeof(theme), 1);
  // Only remap artwork under the six UI colors, never change document indices.
  for (i = BG; i < 256; i++) {
    if (i >= colors) {
      display[i] = EDGE;
      continue;
    }
    word best = 65535, j;
    for (j = 1; j < BG; j++) {
      int r = (rgb[i] >> 11) - (rgb[j] >> 11), g = ((rgb[i] >> 5) & 63) - ((rgb[j] >> 5) & 63),
          b = (rgb[i] & 31) - (rgb[j] & 31);
      word distance = 4 * (r * r + b * b) + g * g;
      if (distance < best) {
        best = distance;
        display[i] = j;
      }
    }
  }
}
void preview_color(word value) {
  // The editor renders transparent pixels with the checkerboard. Slot
  // zero can show the precise draft color even for a full palette.
  transfer(VIDEO, VID_MEM_PALETTE_OFFSET, &value, 2, 1);
}
void init_memory(void) { os = read_page; }
void begin_video(void) {
  byte border = BG;

  transfer(VIDEO, VID_MEM_PALETTE_OFFSET, original, 512, 0);
  gfx_enable_screen(0);
  gfx_initialize(ZVB_CTRL_VID_MODE_BITMAP_320_MODE, &gfx);
  transfer(BITMAP + 3, 16383, &border, 1, 1);
  palette(0);
  box(0, 0, 320, 200, BG);
  gfx_enable_screen(1);
}
void end_video(void) {
  transfer(VIDEO, VID_MEM_PALETTE_OFFSET, original, 512, 1);
  ioctl(DEV_STDOUT, CMD_RESET_SCREEN, 0);
}
// Five columns per glyph, bit zero at the top. Lower case folds for labels.
static const byte font[][5] = {{0},
                               {0, 0, 95},
                               {3, 0, 3},
                               {20, 127, 20, 127, 20},
                               {36, 42, 127, 42, 18},
                               {99, 19, 8, 100, 99},
                               {54, 73, 85, 34, 80},
                               {0, 3},
                               {0, 28, 34, 65},
                               {0, 65, 34, 28},
                               {20, 8, 62, 8, 20},
                               {8, 8, 62, 8, 8},
                               {0, 80, 48},
                               {8, 8, 8, 8, 8},
                               {0, 96, 96},
                               {64, 32, 16, 8, 4},
                               {62, 81, 73, 69, 62},
                               {0, 66, 127, 64},
                               {98, 81, 73, 73, 70},
                               {34, 65, 73, 73, 54},
                               {24, 20, 18, 127, 16},
                               {39, 69, 69, 69, 57},
                               {62, 73, 73, 73, 50},
                               {1, 113, 9, 5, 3},
                               {54, 73, 73, 73, 54},
                               {38, 73, 73, 73, 62},
                               {0, 54, 54},
                               {0, 86, 54},
                               {8, 20, 34, 65},
                               {20, 20, 20, 20, 20},
                               {65, 34, 20, 8},
                               {2, 1, 81, 9, 6},
                               {62, 65, 93, 85, 30},
                               {126, 9, 9, 9, 126},
                               {127, 73, 73, 73, 54},
                               {62, 65, 65, 65, 34},
                               {127, 65, 65, 34, 28},
                               {127, 73, 73, 73, 65},
                               {127, 9, 9, 9, 1},
                               {62, 65, 73, 73, 122},
                               {127, 8, 8, 8, 127},
                               {0, 65, 127, 65},
                               {32, 64, 65, 63, 1},
                               {127, 8, 20, 34, 65},
                               {127, 64, 64, 64, 64},
                               {127, 2, 12, 2, 127},
                               {127, 4, 8, 16, 127},
                               {62, 65, 65, 65, 62},
                               {127, 9, 9, 9, 6},
                               {62, 65, 81, 33, 94},
                               {127, 9, 25, 41, 70},
                               {38, 73, 73, 73, 50},
                               {1, 1, 127, 1, 1},
                               {63, 64, 64, 64, 63},
                               {31, 32, 64, 32, 31},
                               {127, 32, 24, 32, 127},
                               {99, 20, 8, 20, 99},
                               {7, 8, 112, 8, 7},
                               {97, 81, 73, 69, 67},
                               {0, 127, 65, 65},
                               {4, 8, 16, 32, 64},
                               {0, 65, 65, 127},
                               {4, 2, 1, 2, 4},
                               {64, 64, 64, 64, 64},
                               {0, 1, 2, 4},
                               {32, 84, 84, 84, 120},
                               {127, 72, 68, 68, 56},
                               {56, 68, 68, 68, 32},
                               {56, 68, 68, 72, 127},
                               {56, 84, 84, 84, 24},
                               {8, 126, 9, 1, 2},
                               {12, 82, 82, 82, 62},
                               {127, 8, 4, 4, 120},
                               {0, 68, 125, 64},
                               {32, 64, 68, 61},
                               {127, 16, 40, 68},
                               {0, 65, 127, 64},
                               {124, 4, 24, 4, 120},
                               {124, 8, 4, 4, 120},
                               {56, 68, 68, 68, 56},
                               {124, 20, 20, 20, 8},
                               {8, 20, 20, 24, 124},
                               {124, 8, 4, 4, 8},
                               {72, 84, 84, 84, 32},
                               {4, 63, 68, 64, 32},
                               {60, 64, 64, 32, 124},
                               {28, 32, 64, 32, 28},
                               {60, 64, 48, 64, 60},
                               {68, 40, 16, 40, 68},
                               {12, 80, 80, 80, 60},
                               {68, 100, 84, 76, 68}};
void label(word x, byte y, const char *s, byte ink, byte paper) {
  static byte row[320];
  byte bit, c;
  word n;
  const char *p;
  const byte *glyph;
  for (bit = 1; bit < 128; bit <<= 1) {
    n = 0;
    p = s;
    while (*p && x + n + 6 <= 320) {
      c = *p++;
      if (c < 32 || c > 122)
        c = '?';
      glyph = font[c - 32];
      row[n++] = (glyph[0] & bit) ? ink : paper;
      row[n++] = (glyph[1] & bit) ? ink : paper;
      row[n++] = (glyph[2] & bit) ? ink : paper;
      row[n++] = (glyph[3] & bit) ? ink : paper;
      row[n++] = (glyph[4] & bit) ? ink : paper;
      row[n++] = paper;
    }
    if (n)
      span(x, y++, row, n, 1);
  }
}
void number(word x, byte y, word n, byte ink, byte paper) {
  char s[4];
  s[3] = 0;
  for (byte i = 3; i;) {
    s[--i] = '0' + n % 10;
    n /= 10;
  }
  label(x, y, s, ink, paper);
}
