#include "text.h"

static uint16_t *out;
static int column;

void drawInto(int y, uint16_t *row) {
  out = row;
  column = WIDTH - 1 - y;
}

static uint16_t packed(Shade c) { return (c.r >> 3) << 11 | (c.g >> 2) << 5 | c.b >> 3; }

void box(int left, int top, int right, int bottom, Shade shade) {
  if (column < left || column >= right) return;
  for (int y = top; y < bottom; y++) out[y] = packed(shade);
}

void arrow(int left, int middle, int width, int height, bool up, Shade shade) {
  if (column < left || column >= left + width) return;
  int away = column - left - width / 2;
  int tall = height - height * 2 * (away < 0 ? -away : away) / width;
  int top = up ? middle + height / 2 - tall : middle - height / 2;
  box(column, top, column + 1, top + tall, shade);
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

int widthOf(const Font &font, const char *text) {
  int width = 0;
  while (*text) {
    const Glyph *glyph = glyphOf(font, decode(text));
    width += glyph ? glyph->width : font.height / 3;
  }
  return width;
}

void text(const Font &font, const char *line, int left, int top, Shade shade) {
  while (*line && left <= column) {
    const Glyph *glyph = glyphOf(font, decode(line));
    int width = glyph ? glyph->width : font.height / 3;
    if (glyph && column < left + width) {
      const uint8_t *run = font.runs + glyph->at;
      int first = (column - left) * font.height, rest = (*run >> 4) + 1;
      while (first >= rest) {
        first -= rest;
        rest = (*++run >> 4) + 1;
      }
      rest -= first;
      for (int y = 0; y < font.height; y++) {
        if (!rest) rest = (*++run >> 4) + 1;
        rest--;
        int share = *run & 15;
        if (!share) continue;
        uint16_t under = out[top + y];
        int r = (under >> 11) << 3, g = (under >> 5 & 63) << 2, b = (under & 31) << 3;
        out[top + y] = packed({r + (shade.r - r) * share / 15, g + (shade.g - g) * share / 15, b + (shade.b - b) * share / 15});
      }
    }
    left += width;
  }
}

void centered(const Font &font, const char *line, int top, Shade shade) {
  text(font, line, (WIDTH - widthOf(font, line)) / 2, top, shade);
}
