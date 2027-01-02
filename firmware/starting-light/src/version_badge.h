#pragma once
#include <stdint.h>

// Writes into the lower right corner of a picture that is already in the row.
void versionBadgeRow(const char *version, int y, uint16_t *row);
