#include "web.h"

#include <ArduinoJson.h>
#include <ctype.h>

#include "device.h"
#include "esp_http_server.h"
#include "page.h"
#include "update.h"

static const char *running;

static esp_err_t sendJson(httpd_req_t *request, const JsonDocument &message) {
  String text;
  serializeJson(message, text);
  httpd_resp_set_type(request, "application/json");
  return httpd_resp_send(request, text.c_str(), text.length());
}

static esp_err_t getPage(httpd_req_t *request) {
  httpd_resp_set_type(request, "text/html; charset=utf-8");
  return httpd_resp_send(request, PAGE, sizeof PAGE - 1);
}

// A name that is rebound to this address must not open the page to a foreign website.
static bool addressedByNumber(httpd_req_t *request) {
  char host[32] = "";
  if (httpd_req_get_hdr_value_str(request, "Host", host, sizeof host) != ESP_OK) return false;
  for (const char *c = host; *c; c++) {
    if (!isdigit((unsigned char)*c) && *c != '.' && *c != ':') return false;
  }
  return true;
}

static esp_err_t getStatus(httpd_req_t *request) {
  if (!addressedByNumber(request)) return httpd_resp_send_err(request, HTTPD_403_FORBIDDEN, "use the address");
  DeviceSnapshot snapshot;
  deviceRead(snapshot);
  JsonDocument message;
  message["version"] = running;
  message["ssid"] = snapshot.ssid;
  message["websocket"] = snapshot.websocket;
  message["ip"] = snapshot.ip;
  message["wifi"] = snapshot.wifi;
  message["setup"] = snapshot.setup;
  message["race"] = snapshot.race;
  message["bluetooth"] = snapshot.bluetooth;
  message["remote"] = snapshot.remote;
  message["sdCard"] = snapshot.sdCard;
  message["rotated"] = snapshot.rotated;
  message["brightness"] = snapshot.brightness;
  message["interval"] = snapshot.interval;
  updateDescribe(message.as<JsonObject>());
  return sendJson(request, message);
}

// Only a request a foreign website cannot send without a preflight.
static bool posted(httpd_req_t *request, JsonDocument &message) {
  char type[32] = "";
  httpd_req_get_hdr_value_str(request, "Content-Type", type, sizeof type);
  char body[640];
  bool parsed = false;
  if (addressedByNumber(request) && strcmp(type, "application/json") == 0 && request->content_len < sizeof body) {
    size_t length = 0;
    while (length < request->content_len) {
      int received = httpd_req_recv(request, body + length, request->content_len - length);
      if (received <= 0) break;
      length += received;
    }
    parsed = length == request->content_len && !deserializeJson(message, body, length);
  }
  if (!parsed) httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "bad request");
  return parsed;
}

static esp_err_t refuse(httpd_req_t *request) {
  return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "not possible");
}

static esp_err_t postConfig(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  DeviceAction action = {};
  action.kind = ActionKind::Config;
  strlcpy(action.ssid, message["ssid"] | "", sizeof action.ssid);
  strlcpy(action.password, message["password"] | "", sizeof action.password);
  strlcpy(action.websocket, message["websocket"] | "", sizeof action.websocket);
  if (!devicePost(action)) return refuse(request);
  return httpd_resp_sendstr(request, "ok");
}

static esp_err_t postDisplay(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  DeviceAction action = {};
  action.kind = ActionKind::Display;
  action.rotated = message["rotated"].is<bool>() ? message["rotated"].as<bool>() : -1;
  int brightness = message["brightness"] | -1;
  action.brightness = brightness >= 10 && brightness <= 100 ? brightness : -1;
  int interval = message["interval"] | -1;
  action.interval = interval >= INTERVAL_MIN && interval <= INTERVAL_MAX ? interval : -1;
  if (!devicePost(action)) return refuse(request);
  return httpd_resp_sendstr(request, "ok");
}

static esp_err_t postTest(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  DeviceAction action = {};
  action.kind = ActionKind::Test;
  if (!devicePost(action)) return refuse(request);
  return httpd_resp_sendstr(request, "ok");
}

static esp_err_t postScan(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  String networks = deviceScan();
  if (networks.isEmpty()) {
    httpd_resp_set_status(request, "409 Conflict");
    return httpd_resp_sendstr(request, "busy");
  }
  httpd_resp_set_type(request, "application/json");
  return httpd_resp_send(request, networks.c_str(), networks.length());
}

static esp_err_t postUpdate(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  if (!updateInstall()) return refuse(request);
  return httpd_resp_sendstr(request, "ok");
}

void webBegin(const char *version) {
  running = version;
  httpd_config_t options = HTTPD_DEFAULT_CONFIG();
  options.max_open_sockets = 3;
  options.lru_purge_enable = true;
  options.stack_size = 6144;
  httpd_handle_t server;
  if (httpd_start(&server, &options) != ESP_OK) return;
  const httpd_uri_t routes[] = {
      {"/", HTTP_GET, getPage, NULL},
      {"/status", HTTP_GET, getStatus, NULL},
      {"/config", HTTP_POST, postConfig, NULL},
      {"/display", HTTP_POST, postDisplay, NULL},
      {"/test", HTTP_POST, postTest, NULL},
      {"/scan", HTTP_POST, postScan, NULL},
      {"/update", HTTP_POST, postUpdate, NULL},
  };
  for (const httpd_uri_t &route : routes) httpd_register_uri_handler(server, &route);
}
