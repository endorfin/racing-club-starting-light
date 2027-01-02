#pragma once
#include <stdint.h>

struct LapView {
  uint16_t lap;
  uint16_t rounds;
  char time[13];
  char note[17];
  bool best;
  // 0 without opponents.
  uint16_t place;
  // 1 after a place gained with this lap, -1 after one lost.
  int8_t trend;
  bool finished;
  bool placeShown;
};

// Reads the fields of CMD_LAP: lap, rounds, time, note, best, place, trend, finished; separated by tabs.
bool lapRead(const char *fields, LapView &into);
bool lapSame(const LapView &a, const LapView &b);
void lapRow(const LapView &view, int y, uint16_t *row);
