#pragma once

#include <PNGdec.h>
#include "SD_Card.h"
#include "Display_ST7789.h"

#define BOOT_KEY_PIN     9
#define MAX_IMAGE_WIDTH   172 // Adjust for your images

extern PNG png;

void Search_Image(const char* directory, const char* fileExtension);
void Show_Image(const char * filePath);
void Display_Image(const char* directory, uint16_t ID);
bool Image_Next(const char* directory, const char* fileExtension);
