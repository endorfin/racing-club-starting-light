#include "remote.h"

#include <ArduinoJson.h>
#include <Preferences.h>

#include "esp_crt_bundle.h"
#include "esp_random.h"
#include "esp_transport.h"
#include "lwip/sockets.h"
#include "mbedtls/base64.h"
#include "mbedtls/sha256.h"
#include "mqtt_client.h"
#include "network.h"

#define BROKER "wss://mqtt.carrera-hybrid-racing-club.de"
#define IN_USE_MS 60000
#define QUEUE_LENGTH 8

static const char *running;
static esp_mqtt_client_handle_t client;
static SemaphoreHandle_t mutex;
static QueueHandle_t commands;
static char secret[44];
static char address[44];
static char key[23];
static char root[56];
static char statusTopic[64];
static bool paired;
static bool started;
static bool paused;
static volatile bool connected;
static volatile bool used;
static volatile uint32_t usedAt;

static void toBase64url(const uint8_t *data, size_t length, char *out, size_t size) {
  char text[48];
  size_t written = 0;
  out[0] = 0;
  if (mbedtls_base64_encode((unsigned char *)text, sizeof text, &written, data, length) != 0) return;
  while (written && text[written - 1] == '=') written--;
  text[written] = 0;
  for (char *c = text; *c; c++) {
    if (*c == '+') *c = '-';
    if (*c == '/') *c = '_';
  }
  strlcpy(out, text, size);
}

static void randomText(char *out, size_t size, size_t bytes) {
  uint8_t random[32];
  esp_fill_random(random, bytes);
  toBase64url(random, bytes, out, size);
}

static void nameTopics() {
  uint8_t digest[32];
  mbedtls_sha256((const uint8_t *)secret, strlen(secret), digest, 0);
  toBase64url(digest, sizeof digest, address, sizeof address);
  snprintf(root, sizeof root, "chost/%s", address);
  snprintf(statusTopic, sizeof statusTopic, "%s/status", root);
}

static void loadIdentity() {
  Preferences store;
  store.begin("remote", false);
  strlcpy(secret, store.getString("secret", "").c_str(), sizeof secret);
  strlcpy(key, store.getString("key", "").c_str(), sizeof key);
  store.end();
  paired = secret[0] && key[0];
  if (paired) nameTopics();
}

static void createIdentity() {
  randomText(secret, sizeof secret, 32);
  randomText(key, sizeof key, 16);
  Preferences store;
  store.begin("remote", false);
  store.putString("secret", secret);
  store.putString("key", key);
  store.end();
  nameTopics();
  paired = true;
}

static void publish(const char *topic, const JsonDocument &message, int qos, bool retain) {
  String text;
  serializeJson(message, text);
  esp_mqtt_client_publish(client, topic, text.c_str(), text.length(), qos, retain);
}

static void answer(const char *to, const char *id, const char *field, const char *value) {
  char topic[104];
  snprintf(topic, sizeof topic, "%s/res/%s", root, to);
  JsonDocument message;
  message["id"] = id;
  message[field] = value;
  publish(topic, message, 0, false);
}

static void received(esp_mqtt_event_handle_t event) {
  if (event->current_data_offset || event->data_len != event->total_data_len) return;
  RemoteCommand command = {};
  if (!remoteClientOf(event->topic, event->topic_len, root, command.client)) return;
  JsonDocument message;
  if (deserializeJson(message, event->data, event->data_len)) return;
  strlcpy(command.id, message["id"] | "", sizeof command.id);
  const char *text = message["command"] | "";
  if (!remoteSameKey(message["key"] | "", key)) return answer(command.client, command.id, "error", "key");
  if (!remoteAllows(text) || strlen(text) > REMOTE_COMMAND_MAX) {
    return answer(command.client, command.id, "error", "refused");
  }
  usedAt = millis();
  used = true;
  strlcpy(command.text, text, sizeof command.text);
  if (xQueueSend(commands, &command, 0) != pdTRUE) answer(command.client, command.id, "error", "busy");
}

// Without this, small answers wait for the next packet of the other side.
static void sendAtOnce() {
  char scheme[] = "wss";
  esp_transport_handle_t transport = esp_mqtt_client_get_transport(client, scheme);
  int socket = transport ? esp_transport_get_socket(transport) : -1;
  int on = 1;
  if (socket >= 0) setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
}

static void onEvent(void *unused, esp_event_base_t base, int32_t id, void *data) {
  if (id == MQTT_EVENT_CONNECTED) {
    sendAtOnce();
    char filter[72];
    snprintf(filter, sizeof filter, "%s/req/+", root);
    esp_mqtt_client_subscribe_single(client, filter, 0);
    JsonDocument message;
    message["online"] = true;
    message["kind"] = "starting-light";
    message["version"] = running;
    publish(statusTopic, message, 1, true);
    connected = true;
    printf("remote: connected\r\n");
  } else if (id == MQTT_EVENT_DISCONNECTED) {
    if (connected) printf("remote: disconnected\r\n");
    connected = false;
  } else if (id == MQTT_EVENT_DATA) {
    received((esp_mqtt_event_handle_t)data);
  }
}

static void createClient() {
  if (!commands) commands = xQueueCreate(QUEUE_LENGTH, sizeof(RemoteCommand));
  esp_mqtt_client_config_t options = {};
  options.broker.address.uri = BROKER;
  options.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
  options.credentials.client_id = address;
  options.credentials.username = address;
  options.credentials.authentication.password = secret;
  options.session.keepalive = 15;
  options.session.last_will.topic = statusTopic;
  options.session.last_will.msg = "{\"online\":false}";
  options.session.last_will.qos = 1;
  options.session.last_will.retain = 1;
  options.network.reconnect_timeout_ms = 2000;
  options.buffer.size = 1024;
  options.buffer.out_size = 1024;
  options.task.stack_size = 6144;
  // Above the priority of the loop, a secure connection would stall the lights for seconds.
  options.task.priority = 1;
  client = esp_mqtt_client_init(&options);
  if (client) esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, onEvent, NULL);
}

static void stop() {
  if (!started) return;
  // A clean goodbye would leave the last "online" standing at the broker.
  if (connected) esp_mqtt_client_publish(client, statusTopic, "{\"online\":false}", 0, 1, 1);
  esp_mqtt_client_stop(client);
  connected = false;
  started = false;
}

void remoteBegin(const char *version) {
  running = version;
  mutex = xSemaphoreCreateMutex();
  loadIdentity();
}

void remoteLoop() {
  if (!paired || started || !networkConnected()) return;
  if (xSemaphoreTake(mutex, 0) != pdTRUE) return;
  if (!paused) {
    if (!client) createClient();
    started = client && esp_mqtt_client_start(client) == ESP_OK;
  }
  xSemaphoreGive(mutex);
}

String remotePair() {
  if (!paired) createIdentity();
  return String(address) + "," + key;
}

void remoteForget() {
  xSemaphoreTake(mutex, portMAX_DELAY);
  stop();
  if (client) esp_mqtt_client_destroy(client);
  client = nullptr;
  paired = false;
  used = false;
  Preferences store;
  store.begin("remote", false);
  store.clear();
  store.end();
  xSemaphoreGive(mutex);
}

bool remoteTake(RemoteCommand &command) { return commands && xQueueReceive(commands, &command, 0) == pdTRUE; }

void remoteAnswer(const RemoteCommand &command, const String &message) {
  if (connected) answer(command.client, command.id, "message", message.c_str());
}

bool remoteConnected() { return connected; }
bool remoteInUse() {
  uint32_t last = usedAt;
  return connected && used && millis() - last < IN_USE_MS;
}

// An update does not fit into the memory next to the connection to the broker.
void remotePause(bool pause) {
  xSemaphoreTake(mutex, portMAX_DELAY);
  paused = pause;
  if (pause) stop();
  xSemaphoreGive(mutex);
}
