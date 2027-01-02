#pragma once
#include <stdint.h>

#include "lights.h"

// The panel lies on its side: one of its rows is a column of the picture, seen from the left.
#define WIDTH PANEL_HEIGHT
#define HEIGHT PANEL_WIDTH

struct Glyph {
  uint16_t code;
  uint8_t width;
  uint16_t at;
};

struct Font {
  uint8_t height;
  uint8_t count;
  const Glyph *glyphs;
  const uint8_t *runs;
};

struct Shade {
  int r, g, b;
};

static const Shade DARK = {37, 37, 37}, WHITE = {255, 255, 255}, MUTED = {160, 160, 160}, GREEN = {9, 207, 33};

// Everything below draws only what falls into the panel row set here.
void drawInto(int y, uint16_t *row);
void box(int left, int top, int right, int bottom, Shade shade);
void arrow(int left, int middle, int width, int height, bool up, Shade shade);
int widthOf(const Font &font, const char *text);
void text(const Font &font, const char *line, int left, int top, Shade shade);
void centered(const Font &font, const char *line, int top, Shade shade);
