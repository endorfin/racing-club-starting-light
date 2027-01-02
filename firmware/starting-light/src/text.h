#pragma once
#include <stdint.h>

struct Glyph {
  uint16_t code;
  uint8_t width;
  uint16_t at;
};

struct Font {
  uint8_t height;
  uint8_t count;
  const Glyph *glyphs;
  const uint8_t *bits;
};
