#include "lights.h"

#include <string.h>

// Lengths are in sixteenths of a pixel; the ESP32-C6 has no floating point unit.
#define UNIT 16
#define RADIUS 379
#define STEP (59 * UNIT)
#define ROW_STEP (60 * UNIT)

struct Color {
  int r, g, b;
};

struct Style {
  Color body;
  int gloss;
};

static const Color GROUND = {37, 37, 37}, RIM = {30, 29, 29}, WHITE = {255, 255, 255};
static const Style STYLES[] = {
    {{49, 49, 49}, 51}, {{196, 26, 16}, 51}, {{242, 172, 12}, 50}, {{9, 207, 33}, 125}, {{9, 130, 207}, 125}};

Lights lightsOf(Lamp color, int lit) {
  Lights lights = {LAMPS_MAX, {}};
  for (int i = 0; i < lit && i < LAMPS_MAX; i++) lights.lamps[i] = color;
  return lights;
}

bool lightsRead(const char *pattern, int count, Lights &into) {
  if (strlen(pattern) != 7 || strspn(pattern, "01") != 7) return false;
  int red = 0;
  for (int i = 0; i < 5; i++) red += pattern[i] == '1';
  bool green = pattern[5] == '1', blue = pattern[6] == '1';
  if (count != 4) {
    into = blue ? lightsOf(Lamp::Blue, 5) : green && !red ? lightsOf(Lamp::Green, 5) : lightsOf(green ? Lamp::Yellow : Lamp::Red, red);
    return true;
  }
  static const Lamp CHOST[] = {Lamp::Red, Lamp::Red, Lamp::Yellow, Lamp::Green};
  int lit = green ? (red ? 3 : 4) : red > 2 ? 2 : red;
  into = {4, {}};
  for (int i = 0; i < 4; i++) into.lamps[i] = blue ? Lamp::Blue : i < lit ? CHOST[i] : Lamp::Off;
  return true;
}

Lamp lastLitColor(const Lights &lights) {
  for (int i = lights.count - 1; i >= 0; i--) {
    if (lights.lamps[i] != Lamp::Off) return lights.lamps[i];
  }
  return Lamp::Off;
}

// How much of a pixel lies in a circle around the origin, 0 to 256.
static int covered(int x, int y, int radius) {
  int share = 128 + (radius * radius - x * x - y * y) * 8 / radius;
  return share < 0 ? 0 : share > 256 ? 256 : share;
}

static Color mix(Color from, Color to, int share) {
  return {from.r + (to.r - from.r) * share / 256, from.g + (to.g - from.g) * share / 256,
          from.b + (to.b - from.b) * share / 256};
}

static uint16_t packed(Color color) { return (color.r >> 3) << 11 | (color.g >> 2) << 5 | color.b >> 3; }

static Color lampAt(int x, int y, const Style &style) {
  Color color = mix(GROUND, RIM, covered(x, y, RADIUS * 111 / 100));
  int body = covered(x, y, RADIUS);
  if (!body) return color;
  color = mix(color, style.body, body);
  int groove = covered(x, y, RADIUS * 94 / 100) - covered(x, y, RADIUS * 86 / 100);
  if (groove > 0) color = mix(color, {0, 0, 0}, groove * 36 / 256);
  int shift = RADIUS * 39 / 100;
  int gloss = covered(x, y, RADIUS * 75 / 100) * (256 - covered(x + shift, y + shift, RADIUS * 113 / 100)) / 256;
  return gloss ? mix(color, WHITE, gloss * style.gloss / 256) : color;
}

void lightsRow(const Lights &lights, int y, uint16_t *row) {
  for (int x = 0; x < PANEL_WIDTH; x++) row[x] = packed(GROUND);
  int reach = RADIUS * 111 / 100 + UNIT;
  for (int i = 0; i < lights.count; i++) {
    // The first lamp is the lowest: the panel lies on its side, with its foot to the left.
    int dy = y * UNIT - (319 * UNIT / 2 + (lights.count - 1 - 2 * i) * STEP / 2);
    if (dy < -reach || dy > reach) continue;
    for (int column = 0; column < 2; column++) {
      int center = 171 * UNIT / 2 + (2 * column - 1) * ROW_STEP / 2;
      for (int x = (center - reach) / UNIT; x <= (center + reach) / UNIT; x++) {
        if (x < 0 || x >= PANEL_WIDTH) continue;
        row[x] = packed(lampAt(x * UNIT - center, dy, STYLES[(int)lights.lamps[i]]));
      }
    }
  }
}
