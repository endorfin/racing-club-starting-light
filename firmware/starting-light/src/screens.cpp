#include "screens.h"

#include "LCD_Image.h"
#include "pictures.h"

static Screen wanted = Screen::None;
static Lights wantedLights;
static Screen shown = Screen::None;
static Lights shownLights;
static UpdateView wantedUpdate;
static UpdateView shownUpdate;

static void setLed(Lamp color) {
  // This LED takes green before red.
  switch (color) {
    case Lamp::Red: return rgbLedWrite(RGB_LED_PIN, 0, 255, 0);
    case Lamp::Yellow: return rgbLedWrite(RGB_LED_PIN, 207, 255, 0);
    case Lamp::Green: return rgbLedWrite(RGB_LED_PIN, 255, 0, 0);
    case Lamp::Blue: return rgbLedWrite(RGB_LED_PIN, 0, 0, 255);
    default: return rgbLedWrite(RGB_LED_PIN, 0, 0, 0);
  }
}

static void drawRow(int y, uint16_t *row) { LCD_addWindow(0, y, PANEL_WIDTH - 1, y, row); }

static void drawLights() {
  uint16_t row[PANEL_WIDTH], before[PANEL_WIDTH];
  for (int y = 0; y < PANEL_HEIGHT; y++) {
    lightsRow(wantedLights, y, row);
    if (shown == Screen::Lights) {
      lightsRow(shownLights, y, before);
      if (memcmp(row, before, sizeof row) == 0) continue;
    }
    drawRow(y, row);
  }
}

static void drawUpdate() {
  uint16_t row[PANEL_WIDTH], before[PANEL_WIDTH];
  for (int y = 0; y < PANEL_HEIGHT; y++) {
    updateRow(wantedUpdate, y, row);
    if (shown == Screen::Update) {
      updateRow(shownUpdate, y, before);
      if (memcmp(row, before, sizeof row) == 0) continue;
    }
    drawRow(y, row);
  }
}

static void drawFlag() {
  uint16_t row[PANEL_WIDTH];
  for (int y = 0; y < PANEL_HEIGHT; y++) {
    for (int x = 0; x < PANEL_WIDTH; x++) row[x] = (x / 43 + y / 40) % 2 ? 0x0000 : 0xFFFF;
    drawRow(y, row);
  }
}

static void drawPictureRow(PNGDRAW *line) {
  uint16_t row[PANEL_WIDTH];
  if (line->iWidth != PANEL_WIDTH) return;
  png.getLineAsRGB565(line, row, PNG_RGB565_LITTLE_ENDIAN, 0xffffffff);
  drawRow(line->y, row);
}

static void drawPicture(const uint8_t *data, size_t size) {
  if (png.openFLASH((uint8_t *)data, size, drawPictureRow) != PNG_SUCCESS) return;
  png.decode(NULL, 0);
  png.close();
}

#define PICTURE(name) drawPicture(name, sizeof name)

static void draw() {
  switch (wanted) {
    case Screen::None: return;
    case Screen::Lights:
      drawLights();
      setLed(lastLitColor(wantedLights));
      break;
    case Screen::FinishFlag:
      drawFlag();
      rgbLedWrite(RGB_LED_PIN, 255, 255, 255);
      break;
    case Screen::Finish:
      PICTURE(PICTURE_finish);
      rgbLedWrite(RGB_LED_PIN, 255, 255, 255);
      break;
    case Screen::FalseStart:
      PICTURE(PICTURE_false_start);
      setLed(Lamp::Red);
      break;
    case Screen::Idle:
      PICTURE(PICTURE_carrera_hybrid);
      setLed(Lamp::Blue);
      break;
    case Screen::ConnectWifi:
      PICTURE(PICTURE_connect_wifi);
      setLed(Lamp::Green);
      break;
    case Screen::ConnectWebsocket:
      PICTURE(PICTURE_connect_websocket);
      setLed(Lamp::Blue);
      break;
    case Screen::Update:
      drawUpdate();
      setLed(wantedUpdate.stage == UpdateStage::Failed  ? Lamp::Red
             : wantedUpdate.stage == UpdateStage::Offer ? Lamp::Blue
                                                        : Lamp::Green);
      break;
    case Screen::Setup:
      PICTURE(PICTURE_ap_mode);
      setLed(Lamp::Red);
      break;
  }
  shown = wanted;
  shownLights = wantedLights;
  shownUpdate = wantedUpdate;
}

void screenLights(const Lights &lights) {
  wanted = Screen::Lights;
  wantedLights = lights;
  draw();
}

void screenUpdate(const UpdateView &view) {
  wanted = Screen::Update;
  wantedUpdate = view;
  draw();
}

void screenShow(Screen screen) {
  wanted = screen;
  if (wanted != shown) draw();
}

bool screenIs(Screen screen) { return wanted == screen; }

void screenForget() { shown = Screen::None; }

void screenRestore() {
  if (wanted != shown) draw();
}
