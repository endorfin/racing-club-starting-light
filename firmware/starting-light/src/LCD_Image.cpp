#include "LCD_Image.h"

#include <new>

PNG *png;

bool pngBegin() {
  png = new (std::nothrow) PNG;
  return png;
}

void pngEnd() {
  delete png;
  png = nullptr;
}

File Image_file;

uint16_t Image_CNT;

int16_t xpos = 0;
int16_t ypos = 0;
void * pngOpen(const char *filePath, int32_t *size) {
  Image_file = SD.open(filePath);
  *size = Image_file.size();
  return &Image_file;
}

void pngClose(void *handle) {
  File Image_file = *((File*)handle);
  if (Image_file) Image_file.close();
}

int32_t pngRead(PNGFILE *page, uint8_t *buffer, int32_t length) {
  if (!Image_file) return 0;
  page = page; // Avoid warning
  return Image_file.read(buffer, length);
}

int32_t pngSeek(PNGFILE *page, int32_t position) {
  if (!Image_file) return 0;
  page = page; // Avoid warning
  return Image_file.seek(position);
}
//=========================================v==========================================
//                                      pngDraw
//====================================================================================
// This next function will be called during decoding of the png file to
// render each image line to the TFT.  If you use a different TFT library
// you will need to adapt this function to suit.
// Callback function to draw pixels to the display
static uint16_t lineBuffer[MAX_IMAGE_WIDTH];
void pngDraw(PNGDRAW *pDraw) {
  png->getLineAsRGB565(pDraw, lineBuffer, PNG_RGB565_BIG_ENDIAN, 0xffffffff);
  uint32_t size = pDraw->iWidth;
  for (size_t i = 0; i < size; i++) {
    lineBuffer[i] = (((lineBuffer[i] >> 8) & 0xFF) | ((lineBuffer[i] << 8) & 0xFF00));        //  所有数据修正
  }
  LCD_addWindow(xpos, pDraw->y, xpos + pDraw->iWidth, ypos + pDraw->y + 1,lineBuffer);                   // x_end End index on x-axis (x_end not included)

}
/////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////

static bool isPicture(File &file, const char *extension) {
  const char *name = file.name();
  return !file.isDirectory() && name[0] != '.' && strlen(name) < NAME_MAX_LENGTH && strstr(name, extension);
}

static uint16_t countPictures(const char *directory, const char *extension) {
  File folder = SD.open(directory);
  uint16_t count = 0;
  while (File file = folder.openNextFile()) count += isPicture(file, extension);
  return count;
}

static String pictureAt(const char *directory, const char *extension, uint16_t index) {
  File folder = SD.open(directory);
  while (File file = folder.openNextFile()) {
    if (isPicture(file, extension) && index-- == 0) return String(directory) + "/" + file.name();
  }
  return "";
}

bool Show_Image(const char * filePath)
{
  // printf("Currently display picture %s\r\n",filePath);
  if (!pngBegin()) return false;
  int16_t ret = png->open(filePath, pngOpen, pngClose, pngRead, pngSeek, pngDraw);
  if (ret == PNG_SUCCESS) {
    // printf("image specs: (%d x %d), %d bpp, pixel type: %d\r\n", png.getWidth(), png.getHeight(), png.getBpp(), png.getPixelType());

    uint32_t dt = millis();
    if (png->getWidth() > MAX_IMAGE_WIDTH) {
      printf("Image too wide for allocated line buffer size!\r\n");
    }
    else {
      ret = png->decode(NULL, 0);
    }
    png->close();
    // printf("%d ms\r\n",millis()-dt);
  }
  pngEnd();
  return true;
}

bool Image_Next(const char* directory, const char* fileExtension)
{
  static uint16_t Now_Image = 0;
  if (!Image_CNT) Image_CNT = countPictures(directory, fileExtension);
  if (!Image_CNT) return false;

  Now_Image = Image_CNT > 1 ? (Now_Image + random(1, Image_CNT)) % Image_CNT : 0;
  String path = pictureAt(directory, fileExtension, Now_Image);
  if (path.isEmpty()) {
    Image_CNT = 0;
    return false;
  }
  printf("Show  : %s \r\n", path.c_str());
  return Show_Image(path.c_str());
}
