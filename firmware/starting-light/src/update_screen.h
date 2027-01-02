#pragma once
#include <stdint.h>

enum class UpdateStage : uint8_t { Offer, Loading, Restarting, Failed };

struct UpdateView {
  UpdateStage stage;
  // Of the notice before the start, or of the download.
  uint8_t percent;
  char version[16];
};

void updateRow(const UpdateView &view, int y, uint16_t *row);
