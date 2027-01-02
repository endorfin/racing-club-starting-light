#pragma once
#include "lights.h"
#include "update_screen.h"

#define RGB_LED_PIN 8

enum class Screen : uint8_t { None, Lights, FinishFlag, Finish, FalseStart, Idle, ConnectWifi, ConnectWebsocket, Setup, Update };

// Both draw only what differs from the screen before and set the LED.
void screenLights(const Lights &lights);
void screenShow(Screen screen);
void screenUpdate(const UpdateView &view);
// Something else was drawn over the screen, or the panel was turned.
void screenForget();
bool screenIs(Screen screen);
// Draws the last screen again after screenForget().
void screenRestore();
