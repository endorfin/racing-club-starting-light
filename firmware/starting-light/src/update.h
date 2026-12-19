#pragma once
#include <ArduinoJson.h>

void updateBegin(const char *version);
void updateLoop();
bool updateInstall();
bool updateBusy();
void updateDescribe(JsonObject status);
