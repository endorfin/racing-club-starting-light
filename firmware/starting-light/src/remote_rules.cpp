#include "remote_rules.h"

#include <ctype.h>
#include <string.h>

// Settings, the WLAN password and the key itself are only handed out over Bluetooth.
bool remoteAllows(const char *command) {
  static const char *const plain[] = {"CMD_PING",     "CMD_GET_VERSION", "CMD_SET_IDLE",   "CMD_YELLOW_FLAG",
                                      "CMD_RED_FLAG", "CMD_FINISH_RACE", "CMD_FALSE_START"};
  static const char *const withValue[] = {"CMD_STATUS_SET:", "CMD_COUNTDOWN_SET:", "CMD_SET_LAMPS:", "CMD_LAP:"};
  for (const char *name : plain) {
    if (strcmp(command, name) == 0) return true;
  }
  for (const char *name : withValue) {
    if (strncmp(command, name, strlen(name)) == 0) return true;
  }
  return false;
}

// Takes equally long for every wrong key, so the time tells nothing about it.
bool remoteSameKey(const char *given, const char *key) {
  size_t length = strlen(key);
  if (!length || strlen(given) != length) return false;
  unsigned char different = 0;
  for (size_t i = 0; i < length; i++) different |= given[i] ^ key[i];
  return !different;
}

bool remoteClientOf(const char *topic, size_t length, const char *root, char client[REMOTE_UUID_LENGTH + 1]) {
  static const char REQUEST[] = "/req/";
  size_t start = strlen(root) + sizeof REQUEST - 1;
  if (length != start + REMOTE_UUID_LENGTH || strncmp(topic, root, strlen(root)) != 0) return false;
  if (strncmp(topic + strlen(root), REQUEST, sizeof REQUEST - 1) != 0) return false;
  for (size_t i = start; i < length; i++) {
    if (!isxdigit((unsigned char)topic[i]) && topic[i] != '-') return false;
  }
  memcpy(client, topic + start, REMOTE_UUID_LENGTH);
  client[REMOTE_UUID_LENGTH] = 0;
  return true;
}
