#include "update_screen.h"

#include <stdio.h>

#include "fonts.h"
#include "lights.h"

// The panel lies on its side: one of its rows is a column of the picture, seen from the left.
#define WIDTH PANEL_HEIGHT
#define HEIGHT PANEL_WIDTH

struct Shade {
  int r, g, b;
};

static const Shade DARK = {37, 37, 37}, WHITE = {255, 255, 255}, MUTED = {160, 160, 160}, TRACK = {64, 64, 64},
                   GREEN = {9, 207, 33}, BLUE = {9, 130, 207}, RED = {196, 26, 16};

static uint16_t *out;
static int column;

static uint16_t packed(Shade c) { return (c.r >> 3) << 11 | (c.g >> 2) << 5 | c.b >> 3; }

static void box(int left, int top, int right, int bottom, Shade shade) {
  if (column < left || column >= right) return;
  for (int y = top; y < bottom; y++) out[y] = packed(shade);
}

static int decode(const char *&text) {
  uint8_t first = *text++;
  return first < 0x80 ? first : (first & 0x1F) << 6 | (*text++ & 0x3F);
}

static const Glyph *glyphOf(const Font &font, int code) {
  for (int i = 0; i < font.count; i++) {
    if (font.glyphs[i].code == code) return &font.glyphs[i];
  }
  return nullptr;
}

static int widthOf(const Font &font, const char *text) {
  int width = 0;
  while (*text) {
    const Glyph *glyph = glyphOf(font, decode(text));
    width += glyph ? glyph->width : font.height / 3;
  }
  return width;
}

static void text(const Font &font, const char *line, int left, int top, Shade shade) {
  while (*line && left <= column) {
    const Glyph *glyph = glyphOf(font, decode(line));
    int width = glyph ? glyph->width : font.height / 3;
    if (glyph && column < left + width) {
      const uint8_t *bits = font.bits + glyph->at + (column - left) * font.height / 2;
      for (int y = 0; y < font.height; y++) {
        int share = y & 1 ? bits[y / 2] & 15 : bits[y / 2] >> 4;
        if (!share) continue;
        uint16_t under = out[top + y];
        int r = (under >> 11) << 3, g = (under >> 5 & 63) << 2, b = (under & 31) << 3;
        out[top + y] = packed({r + (shade.r - r) * share / 15, g + (shade.g - g) * share / 15, b + (shade.b - b) * share / 15});
      }
    }
    left += width;
  }
}

static void centered(const Font &font, const char *line, int top, Shade shade) {
  text(font, line, (WIDTH - widthOf(font, line)) / 2, top, shade);
}

static void draw(const UpdateView &view) {
  char line[32];
  box(0, 0, WIDTH, HEIGHT, DARK);
  snprintf(line, sizeof line, "UPDATE %s", view.version);
  int filled = 20 + 280 * view.percent / 100;
  switch (view.stage) {
    case UpdateStage::Offer:
      centered(FONT_large, line, 20, WHITE);
      centered(FONT_small, "STARTET GLEICH", 72, WHITE);
      centered(FONT_small, "BOOT DRÜCKEN FÜR SPÄTER", 102, MUTED);
      box(20, 140, 300, 150, TRACK);
      box(20, 140, filled, 150, BLUE);
      break;
    case UpdateStage::Loading:
      centered(FONT_small, "NICHT AUSSTECKEN", 14, MUTED);
      snprintf(line, sizeof line, "%d%%", view.percent);
      centered(FONT_huge, line, 48, WHITE);
      box(20, 140, 300, 150, TRACK);
      box(20, 140, filled, 150, GREEN);
      break;
    case UpdateStage::Restarting:
      centered(FONT_large, "STARTET NEU", 66, WHITE);
      box(20, 140, 300, 150, GREEN);
      break;
    case UpdateStage::Failed:
      centered(FONT_large, "FEHLER", 46, WHITE);
      centered(FONT_small, "ALTE VERSION LÄUFT WEITER", 102, MUTED);
      box(20, 140, 300, 150, RED);
      break;
  }
}

void updateRow(const UpdateView &view, int y, uint16_t *row) {
  out = row;
  column = WIDTH - 1 - y;
  draw(view);
}
