#pragma once
#include <stddef.h>

#define REMOTE_UUID_LENGTH 36

bool remoteAllows(const char *command);
bool remoteSameKey(const char *given, const char *key);
bool remoteClientOf(const char *topic, size_t length, const char *root, char client[REMOTE_UUID_LENGTH + 1]);
