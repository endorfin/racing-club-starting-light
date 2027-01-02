#include "version_badge.h"

#include "fonts.h"

// The corners of the panel are round.
#define CORNER 16

static const Shade BLACK = {0, 0, 0};

void versionBadgeRow(const char *version, int y, uint16_t *row) {
  drawInto(y, row);
  text(FONT_small, version, WIDTH - CORNER - widthOf(FONT_small, version), HEIGHT - 29, BLACK);
}
