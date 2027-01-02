#include "network.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <algorithm>
#include <vector>

#include "driver/usb_serial_jtag.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_wifi.h"

#define SETUP_AFTER_MS 30000
#define TRIAL_MS 30000
#define STUCK_MS 20000
#define TRIAL_FAILURES 3
#define LINE_MAX 400

static String ssid;
static String password;
static NetworkSaved saved;
static volatile uint32_t offlineSince;
static volatile uint32_t triedAt;
static volatile bool connected;
static volatile bool gotIp;
static char ip[16] = "";
static bool setupOpen;
static QueueHandle_t configLines;

// A WLAN sent over USB is only kept once it let the starting light in.
static struct {
  volatile bool running;
  volatile bool joined;
  volatile int failures;
  volatile int reason;
  uint32_t since;
  String ssid;
  String password;
} trial;

static const char *why(int reason) {
  switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
      return "network";
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_MIC_FAILURE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
      return "password";
    default:
      return "other";
  }
}

static void onEvent(arduino_event_id_t event, arduino_event_info_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    IPAddress(info.got_ip.ip_info.ip.addr).toString().toCharArray(ip, sizeof ip);
    connected = true;
    gotIp = true;
    if (trial.running) trial.joined = true;
  } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    triedAt = millis();
    if (connected) offlineSince = triedAt;
    connected = false;
    int reason = info.wifi_sta_disconnected.reason;
    // Leaving the old WLAN for the trial is no failure of the new one.
    bool left = reason == WIFI_REASON_AUTH_LEAVE || reason == WIFI_REASON_ASSOC_LEAVE ||
                reason == WIFI_REASON_STA_LEAVING;
    if (trial.running && !left) {
      trial.reason = reason;
      trial.failures = trial.failures + 1;
    }
  }
}

// The page that flashed the starting light sends `CONFIG {"ssid":…,"password":…}` or `SCAN` in one line.
static void listen(void *unused) {
  static char line[LINE_MAX];
  size_t length = 0;
  for (;;) {
    char byte;
    if (usb_serial_jtag_read_bytes(&byte, 1, portMAX_DELAY) != 1 || byte == '\r') continue;
    if (byte != '\n') {
      if (length < sizeof line) line[length++] = byte;
      continue;
    }
    bool whole = length < sizeof line;
    line[whole ? length : 0] = 0;
    length = 0;
    bool known = strncmp(line, "CONFIG ", 7) == 0 || strcmp(line, "SCAN") == 0;
    if (whole && known) xQueueSend(configLines, line, 0);
  }
}

static void startListening() {
  configLines = xQueueCreate(2, LINE_MAX);
  usb_serial_jtag_driver_config_t options = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
  if (usb_serial_jtag_driver_install(&options) != ESP_OK) return;
  xTaskCreate(listen, "usb", 4096, NULL, 3, NULL);
}

static String setupPassword() {
  Preferences store;
  store.begin("network", false);
  String password = store.getString("setup", "");
  if (password.length() != 8) {
    char digits[9];
    snprintf(digits, sizeof digits, "%08lu", (unsigned long)(esp_random() % 100000000));
    password = digits;
    store.putString("setup", password);
  }
  store.end();
  return password;
}

static void openSetup() {
  setupOpen = true;
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char name[24];
  snprintf(name, sizeof name, "Startampel-%02X%02X", mac[4], mac[5]);
  String password = setupPassword();
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(name, password.c_str(), 1, 0, 2);
  printf("SETUP: join \"%s\" with password %s, open http://192.168.4.1\r\n", name, password.c_str());
}

static void closeSetup() {
  setupOpen = false;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
}

static void tryNetwork(const String &wantedSsid, const String &wantedPassword) {
  if (trial.running || wantedSsid.isEmpty()) return;
  trial.ssid = wantedSsid;
  trial.password = wantedPassword;
  trial.failures = 0;
  trial.reason = 0;
  trial.joined = false;
  trial.since = millis();
  trial.running = true;
  printf("CONFIG: trying\r\n");
  WiFi.disconnect();
  WiFi.begin(trial.ssid.c_str(), trial.password.c_str());
}

static void failTrial() {
  trial.running = false;
  offlineSince = millis();
  WiFi.disconnect();
  if (!ssid.isEmpty()) WiFi.begin(ssid.c_str(), password.c_str());
  printf("CONFIG: failed %s\r\n", why(trial.reason));
}

static void takeConfigLine() {
  char line[LINE_MAX];
  if (xQueueReceive(configLines, line, 0) != pdTRUE) return;
  if (strcmp(line, "SCAN") == 0) {
    String networks = networkScan();
    printf("NETWORKS %s\r\n", networks.isEmpty() ? "[]" : networks.c_str());
    return;
  }
  JsonDocument message;
  if (deserializeJson(message, line + 7)) return;
  tryNetwork(message["ssid"] | "", message["password"] | "");
}

void networkBegin(const String &wantedSsid, const String &wantedPassword, const char *hostname, NetworkSaved onSaved) {
  ssid = wantedSsid;
  password = wantedPassword;
  saved = onSaved;
  WiFi.onEvent(onEvent);
  WiFi.persistent(false);
  WiFi.setHostname(hostname);
  WiFi.mode(WIFI_STA);
  esp_wifi_set_country_code("DE", true);
  WiFi.setSleep(false);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  if (!ssid.isEmpty()) WiFi.begin(ssid.c_str(), password.c_str());
  offlineSince = triedAt = millis();
  startListening();
}

// After some failures the WiFi library gives up for good.
static void retryWhenStuck() {
  uint32_t last = triedAt;
  if (connected || trial.running || ssid.isEmpty() || millis() - last < STUCK_MS) return;
  triedAt = millis();
  WiFi.disconnect();
  WiFi.begin(ssid.c_str(), password.c_str());
}

void networkLoop() {
  if (gotIp) {
    gotIp = false;
    if (!trial.running) printf("ONLINE http://%s\r\n", ip);
    if (setupOpen) closeSetup();
  }
  if (trial.running) {
    if (trial.joined) {
      trial.running = false;
      printf("CONFIG: saved\r\n");
      saved(trial.ssid, trial.password);
    } else if (trial.failures >= TRIAL_FAILURES || millis() - trial.since > TRIAL_MS) {
      failTrial();
    }
  }
  uint32_t since = offlineSince;
  bool waitedLongEnough = ssid.isEmpty() || millis() - since > SETUP_AFTER_MS;
  if (!connected && !setupOpen && !trial.running && waitedLongEnough) openSetup();
  if (configLines) takeConfigLine();
  retryWhenStuck();
}

bool networkConnected() { return connected; }
bool networkSetupOpen() { return setupOpen; }
const char *networkIp() { return connected ? ip : ""; }

String networkScan() {
  if (trial.running) return "";
  // The WLAN refuses to scan while it is still trying to connect.
  bool retrying = !connected && !ssid.isEmpty();
  if (retrying) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
  }
  int16_t count = WIFI_SCAN_FAILED;
  for (int attempt = 0; attempt < 10 && count == WIFI_SCAN_FAILED; attempt++) {
    count = WiFi.scanNetworks();
    if (count == WIFI_SCAN_FAILED) delay(300);
  }

  JsonDocument found;
  JsonArray list = found.to<JsonArray>();
  std::vector<int> order;
  for (int i = 0; i < count; i++) order.push_back(i);
  std::sort(order.begin(), order.end(), [](int a, int b) { return WiFi.RSSI(a) > WiFi.RSSI(b); });
  std::vector<String> seen;
  for (int i : order) {
    String name = WiFi.SSID(i);
    if (name.isEmpty() || std::find(seen.begin(), seen.end(), name) != seen.end()) continue;
    seen.push_back(name);
    JsonObject network = list.add<JsonObject>();
    network["ssid"] = name;
    network["rssi"] = WiFi.RSSI(i);
    network["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN && WiFi.encryptionType(i) != WIFI_AUTH_OWE;
  }
  WiFi.scanDelete();
  if (retrying) {
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(), password.c_str());
  }
  if (count < 0) return "";
  String text;
  serializeJson(found, text);
  return text;
}
