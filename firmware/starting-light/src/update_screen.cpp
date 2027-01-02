#include "update_screen.h"

#include <stdio.h>

#include "fonts.h"

static const Shade TRACK = {64, 64, 64}, BLUE = {9, 130, 207}, RED = {196, 26, 16};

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
  drawInto(y, row);
  draw(view);
}
