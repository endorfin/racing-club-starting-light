#pragma once
#include <Arduino.h>

// What the page shows; the loop writes it, the web server reads a copy.
struct DeviceSnapshot {
  char ssid[33];
  char websocket[128];
  char ip[16];
  bool wifi;
  bool setup;
  bool race;
  bool bluetooth;
  bool sdCard;
  bool rotated;
  uint8_t brightness;
};

enum class ActionKind : uint8_t { Config, Display, Test, Scan };

// Requests from the web server; the loop carries them out, since only it may touch display and WLAN.
struct DeviceAction {
  ActionKind kind;
  char ssid[33];
  char password[65];
  char websocket[128];
  int8_t rotated;
  int8_t brightness;
};

void deviceBegin();
void deviceWrite(const DeviceSnapshot &snapshot);
void deviceRead(DeviceSnapshot &snapshot);
bool devicePost(const DeviceAction &action);
bool deviceTake(DeviceAction &action);
String deviceScan();
void deviceScanned(const String &networks);
