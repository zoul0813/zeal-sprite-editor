#include "zse.h"
#include "zeal_ui_dark.h"
#include <zos_video.h>
#include <zvb_hardware.h>
#include <zvb_gfx.h>
static const __sfr __banked __at(0xf0) read_page;
static __sfr __at(0xf0) page0;
static byte os;
static word original[256];
static gfx_context gfx;
static zui_rect clip;
static byte fill_row[320];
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
void video_clip(const zui_rect *area) {
  if (area)
    clip = *area;
  else
    clip.w = 0;
}
byte video_crop(zui_rect *area) {
  int16_t right, bottom, clip_right, clip_bottom;
  if (!clip.w)
    return area->w && area->h;
  right = area->x + area->w;
  bottom = area->y + area->h;
  clip_right = clip.x + clip.w;
  clip_bottom = clip.y + clip.h;
  if (area->x < clip.x)
    area->x = clip.x;
  if (area->y < clip.y)
    area->y = clip.y;
  if (right > clip_right)
    right = clip_right;
  if (bottom > clip_bottom)
    bottom = clip_bottom;
  if (right <= area->x || bottom <= area->y)
    return 0;
  area->w = right - area->x;
  area->h = bottom - area->y;
  return 1;
}
void span(word x, byte y, byte *data, word w, byte store) {
  word a, offset, first;
  byte page;
  if (clip.w && store) {
    zui_rect row = {x, y, w, 1};
    if (!video_crop(&row))
      return;
    data += (word)row.x - x;
    x = row.x;
    w = row.w;
  }
  a = address(x, y);
  offset = a & 16383;
  first = 16384 - offset;
  page = BITMAP + (a >> 14);
  if (w > first) {
    transfer(page++, offset, data, first, store);
    offset = 0;
    data += first;
    w -= first;
  }
  transfer(page, offset, data, w, store);
}
void cursor_transfer(void *target, word x, word y, byte w, byte h, byte *data, byte store) {
  word a = address(x, y);
  (void)target;
  while (h--) {
    word offset = a & 16383;
    byte page = BITMAP + (a >> 14);
    if (offset > 16384u - w) {
      byte first = 16384u - offset;
      transfer(page, offset, data, first, store);
      transfer(page + 1, 0, data + first, w - first, store);
    } else transfer(page, offset, data, w, store);
    data += 8;
    a += 320;
  }
}
void box(word x, byte y, word w, byte h, byte color) {
  if (clip.w) {
    zui_rect area = {x, y, w, h};
    if (!video_crop(&area))
      return;
    x = area.x;
    y = area.y;
    w = area.w;
    h = area.h;
  }
  // SDCC's memset fills by copying the destination back into itself.
  // Fill a RAM row so the framebuffer receives writes only.
  memset(fill_row, color, w);
  word a = address(x, y);
  while (h--) {
    word offset = a & 16383, first = 16384 - offset;
    byte page = BITMAP + (a >> 14);
    if (w > first) {
      transfer(page, offset, fill_row, first, 1);
      transfer(page + 1, 0, fill_row, w - first, 1);
    } else
      transfer(page, offset, fill_row, w, 1);
    a += 320;
  }
}
byte display[256];
void palette(byte exact) {
  word i;
  for (i = 0; i < 256; i++)
    display[i] = i;
  transfer(VIDEO, VID_MEM_PALETTE_OFFSET, rgb, 512, 1);
  if (exact)
    return;
  transfer(VIDEO, VID_MEM_PALETTE_OFFSET + BG * 2, (void *)zui_dark_theme.rgb565,
           sizeof(zui_dark_theme.rgb565), 1);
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
zui editor_ui;
static byte ui_row[320];
static void ui_fill(void *target, word x, word y, word w, word h, byte color) {
  (void)target;
  box(x, y, w, h, color);
}
static void ui_write(void *target, word x, word y, const byte *data, word w) {
  (void)target;
  span(x, y, (byte *)data, w, 1);
}
static void ui_frame(void *target, word x, word y, word w, word h, byte color) {
  (void)target;
  box(x, y, w, 1, color);
  if (h < 2) return;
  box(x, y + h - 1, w, 1, color);
  if (h < 3) return;
  box(x, y + 1, 1, h - 2, color);
  if (w > 1) box(x + w - 1, y + 1, 1, h - 2, color);
}
static const zui_renderer ui_renderer = {ui_fill, ui_write, ui_frame};
void init_memory(void) {
  os = read_page;
  zui_init(&editor_ui, &zui_dark_theme, &ui_renderer, 0, 320, 200, ui_row, sizeof(ui_row));
}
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
void label(word x, byte y, const char *s, byte ink, byte paper) {
  zui_label(&editor_ui, x, y, s, ink, paper);
}
void number(word x, byte y, word n, byte ink, byte paper) {
  zui_decimal3(&editor_ui, x, y, n, ink, paper);
}
