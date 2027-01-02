#include "lap_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fonts.h"

#define FIELDS 8
#define TIME_WIDTH (WIDTH - 16)

static const Shade INK = {16, 20, 16}, LOST = {220, 40, 28};

static bool number(const char *text, int lowest, int highest, int &into) {
  char *end;
  long value = strtol(text, &end, 10);
  if (end == text || *end || value < lowest || value > highest) return false;
  into = value;
  return true;
}

bool lapRead(const char *fields, LapView &into) {
  char parts[FIELDS][17] = {};
  int part = 0, length = 0;
  for (const char *c = fields; *c; c++) {
    if (*c == '\t') {
      if (++part == FIELDS) return false;
      length = 0;
    } else {
      if (length == sizeof parts[0] - 1) return false;
      parts[part][length++] = *c;
    }
  }
  int lap, rounds, best, place, trend, finished;
  if (part != FIELDS - 1 || !parts[2][0] || strlen(parts[2]) >= sizeof into.time) return false;
  if (!number(parts[0], 1, 9999, lap) || !number(parts[1], 0, 9999, rounds) || !number(parts[4], 0, 1, best) ||
      !number(parts[5], 0, 999, place) || !number(parts[6], -1, 1, trend) || !number(parts[7], 0, 1, finished)) {
    return false;
  }
  into = {};
  into.lap = lap;
  into.rounds = rounds;
  strcpy(into.time, parts[2]);
  strcpy(into.note, parts[3]);
  into.best = best;
  into.place = place;
  into.trend = trend;
  into.finished = finished;
  return true;
}

bool lapSame(const LapView &a, const LapView &b) {
  return a.lap == b.lap && a.finished == b.finished && strcmp(a.time, b.time) == 0;
}

static const Font &timeFont(const char *time) {
  if (!strpbrk(time, ":.") && widthOf(FONT_time, time) <= TIME_WIDTH) return FONT_time;
  return widthOf(FONT_long, time) <= TIME_WIDTH ? FONT_long : FONT_large;
}

static void drawTime(const LapView &view) {
  Shade ink = view.best ? INK : WHITE;
  char title[24];
  if (view.finished) snprintf(title, sizeof title, view.lap == 1 ? "%u RUNDE" : "%u RUNDEN", view.lap);
  else if (view.rounds) snprintf(title, sizeof title, "RUNDE %u/%u", view.lap, view.rounds);
  else snprintf(title, sizeof title, "RUNDE %u", view.lap);
  box(0, 0, WIDTH, HEIGHT, view.best ? GREEN : DARK);
  centered(FONT_label, title, 5, ink);
  // The comma hangs below the figures, they are what has to sit in the middle.
  const Font &font = timeFont(view.time);
  centered(font, view.time, 80 - font.height * 5 / 12, ink);
  centered(FONT_label, view.note, 140, view.best ? ink : MUTED);
}

static void drawPlace(const LapView &view) {
  char place[8];
  snprintf(place, sizeof place, "%u", view.place);
  int width = widthOf(FONT_place, place);
  int left = (WIDTH - width - (view.trend ? 70 : 0)) / 2;
  box(0, 0, WIDTH, HEIGHT, DARK);
  centered(FONT_label, view.finished ? "IM ZIEL AUF PLATZ" : "PLATZ", 12, WHITE);
  text(FONT_place, place, left, 48, WHITE);
  if (view.trend) arrow(left + width + 20, 102, 50, 44, view.trend > 0, view.trend > 0 ? GREEN : LOST);
}

void lapRow(const LapView &view, int y, uint16_t *row) {
  drawInto(y, row);
  if (view.placeShown) drawPlace(view);
  else drawTime(view);
}
