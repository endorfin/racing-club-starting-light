#pragma once
#include <stdint.h>

#define PANEL_WIDTH 172
#define PANEL_HEIGHT 320
#define LAMPS_MAX 5

enum class Lamp : uint8_t { Off, Red, Yellow, Green, Blue };

// 4 lamps are the lights of a CHOST (red, red, yellow, green), 5 share one color.
struct Lights {
  uint8_t count;
  Lamp lamps[LAMPS_MAX];
};

Lights lightsOf(Lamp color, int lit);
// Reads the 7 digits of CMD_COUNTDOWN_SET: five red, green, blue; red with green is yellow.
bool lightsRead(const char *pattern, int count, Lights &into);
Lamp lastLitColor(const Lights &lights);
void lightsRow(const Lights &lights, int y, uint16_t *row);
