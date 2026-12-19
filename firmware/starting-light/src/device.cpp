#include "device.h"

static SemaphoreHandle_t guard;
static SemaphoreHandle_t scanned;
static QueueHandle_t actions;
static DeviceSnapshot current;
static String networks;

void deviceBegin() {
  guard = xSemaphoreCreateMutex();
  scanned = xSemaphoreCreateBinary();
  actions = xQueueCreate(4, sizeof(DeviceAction));
}

void deviceWrite(const DeviceSnapshot &snapshot) {
  xSemaphoreTake(guard, portMAX_DELAY);
  current = snapshot;
  xSemaphoreGive(guard);
}

void deviceRead(DeviceSnapshot &snapshot) {
  xSemaphoreTake(guard, portMAX_DELAY);
  snapshot = current;
  xSemaphoreGive(guard);
}

bool devicePost(const DeviceAction &action) {
  return xQueueSend(actions, &action, 0) == pdTRUE;
}

bool deviceTake(DeviceAction &action) {
  return xQueueReceive(actions, &action, 0) == pdTRUE;
}

String deviceScan() {
  DeviceAction action = {};
  action.kind = ActionKind::Scan;
  xSemaphoreTake(scanned, 0);
  if (!devicePost(action)) return "";
  if (xSemaphoreTake(scanned, pdMS_TO_TICKS(15000)) != pdTRUE) return "";
  xSemaphoreTake(guard, portMAX_DELAY);
  String found = networks;
  xSemaphoreGive(guard);
  return found;
}

void deviceScanned(const String &found) {
  xSemaphoreTake(guard, portMAX_DELAY);
  networks = found;
  xSemaphoreGive(guard);
  xSemaphoreGive(scanned);
}
