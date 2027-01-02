#pragma once
#include <Arduino.h>

#include "remote_rules.h"

#define REMOTE_COMMAND_MAX 256

struct RemoteCommand {
  char client[REMOTE_UUID_LENGTH + 1];
  char id[REMOTE_UUID_LENGTH + 1];
  char text[REMOTE_COMMAND_MAX + 1];
};

void remoteBegin(const char *version);
void remoteLoop();
// Address and key for a browser that pairs; from then on the starting light connects to the broker.
String remotePair();
void remoteForget();
bool remoteTake(RemoteCommand &command);
void remoteAnswer(const RemoteCommand &command, const String &message);
bool remoteConnected();
bool remoteInUse();
void remotePause(bool pause);
