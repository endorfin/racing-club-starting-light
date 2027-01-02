#pragma once
#include <ArduinoJson.h>

void updateBegin(const char *version);
// Only looks for a new version while idle.
void updateLoop(bool idle);
bool updateInstall();
// A race goes first: the download stops and is offered again.
void updateCancel();
// The version that may be installed, empty after a failed attempt.
const char *updateOffer();
bool updateFailed();
bool updateRestarting();
int updateProgress();
bool updateBusy();
void updateDescribe(JsonObject status);
