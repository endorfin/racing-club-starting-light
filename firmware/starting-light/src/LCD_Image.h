#pragma once

#include <PNGdec.h>
#include "SD_Card.h"
#include "Display_ST7789.h"

#define BOOT_KEY_PIN     9
#define MAX_IMAGE_WIDTH   172 // Adjust for your images

// Takes 48 KB: only between pngBegin() and pngEnd().
extern PNG *png;
bool pngBegin();
void pngEnd();

bool Show_Image(const char * filePath);
bool Image_Next(const char* directory, const char* fileExtension);
