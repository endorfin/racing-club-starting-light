#include <Arduino.h>
#include <ArduinoWebsockets.h> //ArduinoWebsockets 0.5.4
#include <WiFi.h>
#include <Preferences.h>
#include <ArduinoJson.h>

#include "src/SD_Card.h"
#include "src/Display_ST7789.h"
#include "src/LCD_Image.h"
#include "src/device.h"
#include "src/network.h"
#include "src/remote.h"
#include "src/screens.h"
#include "src/update.h"
#include "src/web.h"

// Defensiv: Falls ein zuvor eingebundener Header ein "local"-Makro definiert,
// würde es die BLE-Header zerschießen – daher vor deren Include entfernen.
#ifdef local
  #undef local
#endif

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

#include <esp_mac.h>

using namespace websockets;

/* configuration */
#define PREFERENCES_NAMESPACE "starting_light" // Max 15 chars for ESP32 NVS

/* BLE configuration */
// Eigene UUID-Variante (…CCA9F) zur eindeutigen Geräte-Erkennung im Web-Client —
// RFID-Connector nutzt …CCA9E, LapTime-App …CCA9A
#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9F"
#define CHARACTERISTIC_RX_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9F"
#define CHARACTERISTIC_TX_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9F"

#define IDLE_MS 30000
#define UPDATE_NOTICE_MS 10000
#define LAP_MS 2000

#define WEBSOCKET_PING_INTERVAL 5000
#define WEBSOCKET_RECONNECT_INTERVAL 10000

// build.sh sets the version from version.txt.
#ifndef VERSION
#define VERSION "0.0.0"
#endif
// #define DEBUG

Preferences preferences;

int lampCount = LAMPS_MAX;

LapView lap = {};
unsigned long lapAt = 0;
// A result waits for the flag of CMD_FINISH_RACE.
bool resultWaiting = false;
// After a pause the green light stays for a moment before the lap returns.
bool lapWaiting = false;

String currentStatus = "idle";
unsigned long idleStartTime = 0;
bool sponsorShown = false;
bool updateNotice = false;
bool updatePostponed = false;
unsigned long sponsorAt = 0;
uint16_t sponsorInterval = 10;

// display orientation: true = 180° gedreht (USB-Anschluss rechts)
bool displayRotated = false;

// display backlight control
int backlightLevel = 80;
int lastButtonState = HIGH;                  // Vorheriger Tasterzustand
unsigned long lastDebounceTime = 0;
const unsigned long debounceDelay = 200;     // Entprellzeit in ms

String wifiSsid = "";
String wifiPassword = "";
const char* wifiHostname = "Starting-Light";
bool wifiEverConnected = false;
bool setupShown = false;

WebsocketsClient *websocketClient = nullptr;
String websocketServer = "";
unsigned long websocketLastPing = 0;
unsigned long websocketLastReconnectAttempt = 0;

/* BLE variables */
const String bleName = "Starting-Light";
BLEServer* pServer = NULL;
BLECharacteristic* pTxCharacteristic = NULL;
BLECharacteristic* pRxCharacteristic = NULL;
volatile bool bleConnected = false;
volatile bool bleAdvertising = false;

String lastResponse = "";

String serialCommandBuffer = "";

// BLE-Kommandos werden im Callback nur gepuffert und in loop() verarbeitet -
// Display-/SD-Zugriffe und delay() dürfen nicht im BLE-Task laufen
#define BLE_CMD_MAX_LEN 256
#define BLE_CMD_QUEUE_LEN 8
QueueHandle_t bleCommandQueue = nullptr;

// Logger - nutzt printf (UART0), funktioniert unabhängig vom USB-CDC-Status
void logMsg(const char* format, ...) {
  va_list args;
  va_start(args, format);
  vprintf(format, args);
  va_end(args);
  printf("\r\n");
}

// Antwort loggen und bei BLE-Herkunft zusätzlich an den Client senden
void respond(const String &response, bool fromBle) {
  lastResponse = response;
  logMsg("%s", response.c_str());
  if (fromBle) {
    sendBleResponse(response);
  }
}

// Liefert den Teil eines Befehls nach dem ersten ':' (getrimmt)
String commandPayload(const String &command) {
  String payload = command.substring(command.indexOf(':') + 1);
  payload.trim();
  return payload;
}

void showLamps(Lamp color, int lit) {
  screenLights(lightsOf(color, lit));
}

void printCmdList() {
  logMsg("Available Commands:");
  logMsg(" CMD_GET_CONFIG - Get current configuration");
  logMsg(" CMD_GET_WIFI - Get current WiFi SSID and password");
  logMsg(" CMD_SET_WIFI:<ssid>,<password> - Set WiFi SSID and password");
  logMsg(" CMD_GET_WEBSOCKET_SERVER - Get Websocket server URL");
  logMsg(" CMD_SET_WEBSOCKET_SERVER:<url> - Set Websocket server URL");
  logMsg(" CMD_SAVE_SETTINGS - Save current settings to flash");
  logMsg(" CMD_REBOOT - Reboot device");
  logMsg(" CMD_GET_MAC - Get BLE-MAC address");
  logMsg(" CMD_GET_VERSION - Get firmware version");
  logMsg(" CMD_STATUS_SET:<idle|prepare_for_start|starting|running|suspended|ended> - Set current status");
  logMsg(" CMD_COUNTDOWN_SET:<pattern> - Set countdown lights, 7-digit pattern (e.g. 1111100)");
  logMsg(" CMD_SET_LAMPS:<4|5> - Lights of a CHOST (red, red, yellow, green) or five in one color");
  logMsg(" CMD_SET_ROTATION:<0|1> - Rotate display by 180 degrees (1 = USB on the right)");
  logMsg(" CMD_SET_INTERVAL:<3-300> - Seconds until the next sponsor image");
  logMsg(" CMD_PAIR_REMOTE - Get address and key for control over the internet and switch it on");
  logMsg(" CMD_FORGET_REMOTE - Switch control over the internet off and drop the key");
  logMsg(" CMD_SET_IDLE - Set status to idle and show idle image");
  logMsg(" CMD_YELLOW_FLAG - Show yellow flag image");
  logMsg(" CMD_RED_FLAG - Show red flag image");
  logMsg(" CMD_FINISH_RACE - Show finish race image");
  logMsg(" CMD_FALSE_START - Show false start image");
  logMsg(" CMD_LAP:<lap>\\t<rounds>\\t<time>\\t<note>\\t<best>\\t<place>\\t<trend>\\t<finished> - Show a lap, then the place");
  logMsg("############################");
}

void sendWifiResponse(bool fromBle = false) {
  respond("MSG_GET_WIFI:" + wifiSsid + "," + wifiPassword, fromBle);
}

void sendWebsocketResponse(bool fromBle = false) {
  respond("MSG_GET_WEBSOCKET_SERVER:" + websocketServer, fromBle);
}

void sendVersionResponse(bool fromBle = false) {
  respond("MSG_GET_VERSION:" + String(VERSION), fromBle);
}

void sendMacResponse(bool fromBle = false) {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_BT);
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02X%02X%02X%02X%02X%02X",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  respond("MSG_GET_MAC:" + String(macStr), fromBle);
}

void commandPairRemote(bool fromBle = false) {
  respond("MSG_PAIR_REMOTE:" + remotePair(), fromBle);
}

void commandForgetRemote(bool fromBle = false) {
  remoteForget();
  respond("MSG_FORGET_REMOTE:OK", fromBle);
}

void commandPing(bool fromBle = false) {
  respond("MSG_PONG", fromBle);
}

void commandReboot(bool fromBle = false) {
  respond("MSG_REBOOT:OK", fromBle);
  restartEsp32();
}

void commandGetConfig(bool fromBle = false) {
  sendWifiResponse(fromBle);
  sendWebsocketResponse(fromBle);
  sendVersionResponse(fromBle);
  sendMacResponse(fromBle);
  respond("MSG_GET_ROTATION:" + String(displayRotated ? "1" : "0"), fromBle);
  respond("MSG_GET_INTERVAL:" + String(sponsorInterval), fromBle);
  respond("MSG_GET_CONFIG:OK", fromBle);
}

void commandSetWebsocketServer(String urlData, bool fromBle = false) {
  if (urlData.length() > 0) {
    websocketServer = urlData;
    if (websocketServer.startsWith("ws://") == false && websocketServer.startsWith("wss://") == false) {
      websocketServer = "ws://" + websocketServer;
    }
    respond("MSG_SET_WEBSOCKET_SERVER:OK", fromBle);
  } else {
    respond("MSG_SET_WEBSOCKET_SERVER:INVALID", fromBle);
  }
}

void commandSetWifi(String ssidData, bool fromBle = false) {
  int commaIndex = ssidData.indexOf(',');
  if (commaIndex > 0) {
    wifiSsid = ssidData.substring(0, commaIndex);
    wifiPassword = ssidData.substring(commaIndex + 1);
    wifiSsid.trim();
    wifiPassword.trim();
  }
  else {
    wifiSsid = "";
    wifiPassword = "";
  }
  respond("MSG_SET_WIFI:OK", fromBle);
}

void commandSaveSettings(bool fromBle = false) {
  configurationSave();
  respond("MSG_SAVE_SETTINGS:OK", fromBle);
}

void commandSetRotation(String value, bool fromBle = false) {
  if (value == "0" || value == "1") {
    displayRotated = (value == "1");
    LCD_SetRotation(displayRotated);
    sponsorShown = false;
    screenForget(); // loop() zeichnet das aktuelle Bild in neuer Ausrichtung neu
    respond("MSG_SET_ROTATION:OK", fromBle);
  } else {
    respond("MSG_SET_ROTATION:INVALID", fromBle);
  }
}

void commandSetInterval(String value, bool fromBle = false) {
  int seconds = value.toInt();
  if (seconds < INTERVAL_MIN || seconds > INTERVAL_MAX) {
    respond("MSG_SET_INTERVAL:INVALID", fromBle);
    return;
  }
  sponsorInterval = seconds;
  respond("MSG_SET_INTERVAL:OK", fromBle);
}

bool isValidStatus(const String& s) {
  return s == "idle" ||
         s == "prepare_for_start" ||
         s == "starting" ||
         s == "running" ||
         s == "suspended" ||
         s == "ended";
}

void commandSetStatus(String status, bool fromBle = false) {
  status.trim();
  status.toLowerCase();

  String response = "MSG_STATUS_SET:INVALID";

  if (isValidStatus(status)) {
    currentStatus = status;
    lapWaiting = false;
    if (status != "ended") resultWaiting = false;

    if (status == "idle") {
      lampCount = LAMPS_MAX;
      screenShow(Screen::Idle);
    } else {
      updateCancel();
    }

    response = "MSG_STATUS_SET:OK";
  }

  respond(response, fromBle);
}

void commandSetIdle(bool fromBle = false) {
  commandSetStatus("idle", fromBle);
}

void commandSetCountdown(String pattern, bool fromBle = false) {
  Lights lights;
  if (!lightsRead(pattern.c_str(), lampCount, lights)) {
    respond("MSG_COUNTDOWN_SET:INVALID", fromBle);
    return;
  }

  if (pattern.equals("0000000")) {
    commandSetStatus("prepare_for_start", fromBle);
  } else {
    commandSetStatus("running", fromBle);
  }

  screenLights(lights);
  respond("MSG_COUNTDOWN_SET:OK", fromBle);
}

void commandSetLamps(String count, bool fromBle = false) {
  if (count != "4" && count != "5") {
    respond("MSG_SET_LAMPS:INVALID", fromBle);
    return;
  }
  lampCount = count.toInt();
  respond("MSG_SET_LAMPS:OK", fromBle);
}

void commandFalseStart(bool fromBle = false) {
  commandSetStatus("prepare_for_start", fromBle);
  screenShow(Screen::FalseStart);
  respond("MSG_FALSE_START:OK", fromBle);
}

void showLap() {
  resultWaiting = false;
  lap.placeShown = false;
  lapAt = millis();
  screenLap(lap);
}

void commandLap(const String &fields, bool fromBle = false) {
  LapView next;
  if (!lapRead(fields.c_str(), next)) {
    respond("MSG_LAP:INVALID", fromBle);
    return;
  }
  bool shown = screenIs(Screen::Lap);
  bool flagged = screenIs(Screen::Finish) || (shown && lap.finished);
  commandSetStatus(next.finished ? "ended" : "running", fromBle);

  if (shown && lapSame(lap, next)) {
    next.placeShown = lap.placeShown && next.place;
    lap = next;
    screenLap(lap);
  } else {
    bool resumed = screenIs(Screen::Lights) && !next.finished && lapSame(lap, next);
    lap = next;
    lapAt = millis();
    if (next.finished && !flagged) resultWaiting = true;
    else if (resumed) lapWaiting = true;
    else showLap();
  }
  respond("MSG_LAP:OK", fromBle);
}

// Somebody is controlling the starting light right now.
bool inUse() { return bleConnected || remoteInUse(); }

void followLap() {
  static unsigned long connectedAt = 0;
  unsigned long now = millis();
  if (inUse()) connectedAt = now;
  if (lapWaiting && now - lapAt >= LAP_MS) {
    lapWaiting = false;
    lap.placeShown = lap.place;
    screenLap(lap);
  }
  if (!screenIs(Screen::Lap)) return;
  if (now - connectedAt >= IDLE_MS && now - lapAt >= IDLE_MS) {
    commandSetIdle();
  } else if (!lap.placeShown && lap.place && now - lapAt >= LAP_MS) {
    lap.placeShown = true;
    screenLap(lap);
  }
}

void yellowFlag(bool fromBle = false);
void redFlag(bool fromBle = false);
void finishRace(bool fromBle = false);
bool connectWebsocket(bool showConnectImage = true);

using CmdHandler = void (*)(bool);

struct CmdEntry {
  const char* cmd;
  CmdHandler  fn;
};

static const CmdEntry CMD_TABLE[] = {
  {"CMD_REBOOT",        commandReboot},
  {"CMD_GET_CONFIG",    commandGetConfig},
  {"CMD_GET_WIFI",      sendWifiResponse},
  {"CMD_GET_WEBSOCKET_SERVER", sendWebsocketResponse},
  {"CMD_SAVE_SETTINGS", commandSaveSettings},
  {"CMD_GET_VERSION",   sendVersionResponse},
  {"CMD_GET_MAC",       sendMacResponse},
  {"CMD_PAIR_REMOTE",   commandPairRemote},
  {"CMD_FORGET_REMOTE", commandForgetRemote},
  {"CMD_PING",          commandPing},
  {"CMD_SET_IDLE",      commandSetIdle},
  {"CMD_YELLOW_FLAG",   yellowFlag},
  {"CMD_RED_FLAG",      redFlag},
  {"CMD_FINISH_RACE",   finishRace},
  {"CMD_FALSE_START",   commandFalseStart}
};

void processCommands(String command, bool fromBle = false) {
  if (command.startsWith("CMD_SET_WIFI:")) {
    commandSetWifi(commandPayload(command), fromBle);
    return;
  }

  if (command.startsWith("CMD_SET_WEBSOCKET_SERVER:")) {
    commandSetWebsocketServer(commandPayload(command), fromBle);
    return;
  }

  if (command.startsWith("CMD_COUNTDOWN_SET:")) {
    commandSetCountdown(commandPayload(command), fromBle);
    return;
  }

  if (command.startsWith("CMD_SET_INTERVAL:")) {
    commandSetInterval(commandPayload(command), fromBle);
    return;
  }

  if (command.startsWith("CMD_SET_LAMPS:")) {
    commandSetLamps(commandPayload(command), fromBle);
    return;
  }

  if (command.startsWith("CMD_LAP:")) {
    commandLap(command.substring(strlen("CMD_LAP:")), fromBle);
    return;
  }

  if (command.startsWith("CMD_STATUS_SET:")) {
    commandSetStatus(commandPayload(command), fromBle);
    return;
  }

  if (command.startsWith("CMD_SET_ROTATION:")) {
    commandSetRotation(commandPayload(command), fromBle);
    return;
  }

  for (const auto& e : CMD_TABLE) {
    if (command.equalsIgnoreCase(e.cmd)) {
      e.fn(fromBle);
      return;
    }
  }

  logMsg("Unknown command: %s", command.c_str());
}

// BLE Server Callbacks
class MyServerCallbacks: public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) {
      bleConnected = true;
      logMsg("BLE: client connected");
    }
    void onDisconnect(BLEServer* pServer) {
      bleConnected = false;
      logMsg("BLE: client disconnected");
      pServer->startAdvertising(); // Restart advertising on disconnect
      bleAdvertising = true;
    }
};

class MyRxCharacteristicCallbacks: public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pCharacteristic) {
      String rxData = pCharacteristic->getValue();
      // Validate BLE input length to prevent buffer overflow
      if (rxData.length() > 0 && rxData.length() <= BLE_CMD_MAX_LEN) {
        // Nur puffern - die Verarbeitung erfolgt in loop(), nicht im BLE-Task
        char buffer[BLE_CMD_MAX_LEN + 1];
        rxData.toCharArray(buffer, sizeof(buffer));
        if (bleCommandQueue == nullptr || xQueueSend(bleCommandQueue, buffer, 0) != pdTRUE) {
          logMsg("BLE: command queue full, dropping: %s", buffer);
        }
      }
    }
};

// Function declarations

void sendBleResponse(const String &response) {
  if (bleConnected && pTxCharacteristic != NULL) {
    pTxCharacteristic->setValue(response.c_str());
    pTxCharacteristic->notify();
  }
}

void configurationSave() {
  preferences.putString("wifi_ssid", wifiSsid);
  preferences.putString("wifi_password", wifiPassword);
  preferences.putString("websocket", websocketServer);
  preferences.putBool("rotated", displayRotated);
  preferences.putUChar("brightness", backlightLevel);
  preferences.putUShort("interval", sponsorInterval);
  logMsg("Konfiguration gespeichert.");
}

void configurationLoad() {
  logMsg("Konfiguration laden...");
  wifiSsid = preferences.getString("wifi_ssid", "");
  wifiPassword = preferences.getString("wifi_password", "");
  websocketServer = preferences.getString("websocket", "");
  displayRotated = preferences.getBool("rotated", false);
  backlightLevel = preferences.getUChar("brightness", 80);
  sponsorInterval = constrain(preferences.getUShort("interval", 10), INTERVAL_MIN, INTERVAL_MAX);
  LCD_SetRotation(displayRotated);
  logMsg("WiFi SSID: %s", wifiSsid.c_str());
  logMsg("Websocket Server: %s", websocketServer.c_str());
  logMsg("Display rotated: %s", displayRotated ? "1" : "0");
}

void initBLE() {
  // Queue für BLE-Kommandos (Verarbeitung in loop())
  bleCommandQueue = xQueueCreate(BLE_CMD_QUEUE_LEN, BLE_CMD_MAX_LEN + 1);

  // Create BLE device
  BLEDevice::init(bleName.c_str());

  // Create BLE server
  pServer = BLEDevice::createServer();
  if (pServer == NULL) {
    logMsg("BLE: ERROR - Failed to create BLE server");
    return;
  }
  pServer->setCallbacks(new MyServerCallbacks());

  // Create BLE service
  BLEService *pService = pServer->createService(SERVICE_UUID);

  // Create RX characteristic (receive from client)
  pRxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_RX_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );
  pRxCharacteristic->setCallbacks(new MyRxCharacteristicCallbacks());

  // Create TX characteristic (send to client)
  pTxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_TX_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  pTxCharacteristic->addDescriptor(new BLE2902());

  // Start service
  pService->start();

  // Start advertising
  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
  bleAdvertising = true;

  logMsg("BLE: initialized and advertising");
}

// Bluetooth shares the antenna with the WLAN and slows commands over the internet down.
void followBluetooth() {
  bool wanted = !remoteInUse();
  if (bleConnected || wanted == bleAdvertising) return;
  bleAdvertising = wanted;
  if (wanted) BLEDevice::startAdvertising();
  else BLEDevice::stopAdvertising();
}

bool sdCardPresent = false;

void saveNetwork(const String &ssid, const String &password) {
  wifiSsid = ssid;
  wifiPassword = password;
  configurationSave();
  restartEsp32();
}

void runTest() {
  updateCancel();
  showLamps(Lamp::Off, 0);
  delay(1000);
  for (int i = 1; i < 6; i++) {
    showLamps(Lamp::Red, i);
    delay(900);
  }
  showLamps(Lamp::Green, 5);
  delay(2000);
  commandSetStatus("idle");
  idleStartTime = millis();
}

void processActions() {
  DeviceAction action;
  while (deviceTake(action)) {
    switch (action.kind) {
      case ActionKind::Config:
        if (action.ssid[0]) wifiSsid = action.ssid;
        if (action.password[0]) wifiPassword = action.password;
        websocketServer = "";
        if (action.websocket[0]) commandSetWebsocketServer(action.websocket);
        configurationSave();
        delay(500);
        restartEsp32();
        break;
      case ActionKind::Display:
        if (action.rotated >= 0) commandSetRotation(action.rotated ? "1" : "0");
        if (action.brightness > 0) {
          backlightLevel = action.brightness;
          Set_Backlight(backlightLevel);
        }
        if (action.interval > 0) sponsorInterval = action.interval;
        configurationSave();
        break;
      case ActionKind::Test:
        runTest();
        break;
      case ActionKind::Scan:
        deviceScanned(networkScan());
        break;
    }
  }
}

void followNetwork() {
  networkLoop();
  bool idle = currentStatus == "idle";
  updateLoop(idle);
  if (!networkConnected() && networkSetupOpen() && !setupShown) {
    setupShown = true;
    if (idle) screenShow(Screen::Setup);
  }
  if (networkConnected() && (setupShown || !wifiEverConnected)) {
    bool first = !wifiEverConnected;
    wifiEverConnected = true;
    setupShown = false;
    if (first && websocketServer != "") {
      if (idle) screenShow(Screen::ConnectWebsocket);
      websocketLastReconnectAttempt = millis();
      connectWebsocket(false);
    }
    if (currentStatus == "idle") screenShow(Screen::Idle);
  }
}

void publishSnapshot() {
  DeviceSnapshot snapshot = {};
  wifiSsid.toCharArray(snapshot.ssid, sizeof snapshot.ssid);
  websocketServer.toCharArray(snapshot.websocket, sizeof snapshot.websocket);
  strlcpy(snapshot.ip, networkIp(), sizeof snapshot.ip);
  snapshot.wifi = networkConnected();
  snapshot.setup = networkSetupOpen();
  snapshot.race = websocketClient != nullptr && websocketClient->available();
  snapshot.bluetooth = bleConnected;
  snapshot.remote = remoteConnected();
  snapshot.sdCard = sdCardPresent;
  snapshot.rotated = displayRotated;
  snapshot.brightness = backlightLevel;
  snapshot.interval = sponsorInterval;
  deviceWrite(snapshot);
}

void setup() {
  preferences.begin(PREFERENCES_NAMESPACE, false);

  Serial.begin(115200);
  delay(200);

  pinMode(BOOT_KEY_PIN, INPUT_PULLUP);
  pinMode(RGB_LED_PIN, OUTPUT);

  logMsg("LCD_Init...");
  LCD_Init();
  logMsg("LCD_Init done");

  SD_Init();
  sdCardPresent = SD.cardType() != CARD_NONE;
  logMsg("SD_Init done");

  logMsg("Version: %s", VERSION);
  logMsg("############################");
  printCmdList();

  configurationLoad();
  Set_Backlight(backlightLevel);
  rgbLedWrite(RGB_LED_PIN, 255, 255, 255);
  screensBegin(VERSION);
  screenShow(wifiSsid != "" ? Screen::ConnectWifi : Screen::Idle);

  // reserve buffer for serial commands to prevent fragmentation and ensure we can handle large commands
  serialCommandBuffer.reserve(512);

  deviceBegin();
  networkBegin(wifiSsid, wifiPassword, wifiHostname, saveNetwork);
  webBegin(VERSION);
  remoteBegin(VERSION);
  updateBegin(VERSION);
  initBLE();
  publishSnapshot();
}

void showUpdate(UpdateStage stage, int percent) {
  static UpdateView shownView;
  UpdateView view = {};
  view.stage = stage;
  view.percent = percent;
  strlcpy(view.version, updateOffer(), sizeof view.version);
  if (!sponsorShown && screenIs(Screen::Update) && memcmp(&view, &shownView, sizeof view) == 0) return;
  shownView = view;
  sponsorShown = false;
  screenUpdate(view);
}

void leaveUpdate() {
  if (!screenIs(Screen::Update)) return;
  if (currentStatus != "idle") showLamps(Lamp::Off, 0);
  else screenShow(setupShown ? Screen::Setup : Screen::Idle);
}

// Liefert true, solange das Update die Anzeige braucht
bool followUpdate(bool resting) {
  static unsigned long noticeAt = 0;
  static unsigned long failedAt = 0;
  static bool loading = false;
  bool idle = currentStatus == "idle";

  if (updateBusy()) {
    noticeAt = 0;
    updateNotice = false;
    loading = true;
    if (!idle) leaveUpdate();
    else if (updateRestarting()) showUpdate(UpdateStage::Restarting, 100);
    else showUpdate(UpdateStage::Loading, updateProgress() / 2 * 2); // Zeichnen bremst den Download
    return true;
  }
  if (loading) {
    loading = false;
    if (updateFailed()) failedAt = millis();
  }
  if (idle && failedAt && millis() - failedAt < UPDATE_NOTICE_MS) {
    showUpdate(UpdateStage::Failed, 0);
    return true;
  }
  failedAt = 0;

  if (resting && !updatePostponed && updateOffer()[0]) {
    if (!noticeAt) noticeAt = millis();
    unsigned long passed = millis() - noticeAt;
    updateNotice = true;
    if (passed < UPDATE_NOTICE_MS) showUpdate(UpdateStage::Offer, passed * 100 / UPDATE_NOTICE_MS);
    else updateInstall();
    return true;
  }
  noticeAt = 0;
  updateNotice = false;
  leaveUpdate();
  return false;
}

void loop() {
  processSerialCommands();
  processBleCommands();
  processRemoteCommands();
  followBluetooth();
  processActions();
  followLap();
  followNetwork();
  unsigned long now = millis();

  if (websocketClient != nullptr && websocketClient->available()) {
    websocketClient->poll();
    if(now > (websocketLastPing + WEBSOCKET_PING_INTERVAL)) {
      websocketLastPing = now;
      websocketClient->ping();
    }
  }
  else if (websocketServer != "" && wifiSsid != "" && networkConnected()) {
    // Reconnect mit Intervall - greift auch, wenn der erste Connect fehlschlug
    if (now - websocketLastReconnectAttempt >= WEBSOCKET_RECONNECT_INTERVAL) {
      websocketLastReconnectAttempt = now;
      connectWebsocket(false); // aktuelles Bild nicht durch den Connect-Screen ersetzen
    }
  }
  else if (websocketClient != nullptr) {
    // WiFi weg -> Client aufräumen; WiFi.setAutoReconnect stellt die Verbindung wieder her
    delete websocketClient;
    websocketClient = nullptr;
  }

  static bool wasConnected = false;
  bool connected = inUse();
  if (currentStatus != "idle" || connected != wasConnected) idleStartTime = now;
  wasConnected = connected;
  bool resting = now - idleStartTime >= IDLE_MS;

  if (!followUpdate(resting)) {
    if (!resting || !connected) {
      sponsorShown = false;
    } else if (now - sponsorAt >= sponsorInterval * 1000UL) {
      sponsorAt = now;
      if (Image_Next("/sponsor", ".png")) {
        rgbLedWrite(RGB_LED_PIN, 255, 255, 255);
        sponsorShown = true;
        screenForget();
      }
    }
  }

  // --- Helligkeit regeln bei Tastendruck ---
  int reading = digitalRead(BOOT_KEY_PIN);
  if (reading == LOW && lastButtonState == HIGH && (millis() - lastDebounceTime) > debounceDelay && updateNotice) {
    updatePostponed = true;
    lastDebounceTime = millis();
  } else if (reading == LOW && lastButtonState == HIGH && (millis() - lastDebounceTime) > debounceDelay) {
    backlightLevel += 10;
    if (backlightLevel > 100) backlightLevel = 10; // Von 100 auf 10 zurückspringen
    Set_Backlight(backlightLevel);
    preferences.putUChar("brightness", backlightLevel);

    lastDebounceTime = millis();
  }

  if (!sponsorShown) screenRestore();

  publishSnapshot();

  lastButtonState = reading;
  delay(10);
}

void processBleCommands() {
  if (bleCommandQueue == nullptr) return;

  char buffer[BLE_CMD_MAX_LEN + 1];
  while (xQueueReceive(bleCommandQueue, buffer, 0) == pdTRUE) {
    String command = buffer;
    command.trim();
    if (command.length() > 0) {
      processCommands(command, true);
    }
  }
}

void processRemoteCommands() {
  remoteLoop();
  RemoteCommand command;
  while (remoteTake(command)) {
    lastResponse = "";
    processCommands(command.text);
    remoteAnswer(command, lastResponse);
  }
}

void processSerialCommands() {
  int len = Serial.available();
  if (len > 0) {
    if (len > 254) len = 254;
    char buffer[255];
    int bytesRead = Serial.readBytes(buffer, len);
    buffer[bytesRead] = '\0';
    serialCommandBuffer += buffer;
  }

  // Solange ein Newline gefunden wird, extrahiere und verarbeite Befehle
  int index_newline;
  while ((index_newline = serialCommandBuffer.indexOf('\n')) >= 0) {
    String command = serialCommandBuffer.substring(0, index_newline);
    serialCommandBuffer = serialCommandBuffer.substring(index_newline + 1);

    command.trim();
    if (command.length() > 0) {
      processCommands(command);
    }
  }
}

void restartEsp32() {
  delay(100);
  preferences.end();
  delay(100);
  ESP.restart();
}

bool connectWebsocket(bool showConnectImage) {
  if (showConnectImage) {
    screenShow(Screen::ConnectWebsocket);
  }
  logMsg("Websocket: connect ...");

  if (websocketServer == "") {
    logMsg("Websocket: server not configured.");
    return false;
  }

  if (websocketClient) {
    delete websocketClient;
    websocketClient = nullptr;
  }
  websocketClient = new WebsocketsClient();

  websocketClient->onMessage(onMessageCallback);
  websocketClient->onEvent(onEventsCallback);

  logMsg("Websocket: connecting %s", websocketServer.c_str());

  websocketClient->connect(websocketServer);

  if(websocketClient->available()) {
    logMsg("Websocket: connected");
    websocketClient->send("{\"type\":\"controller_set\",\"data\":{\"controller_id\":\"Z\"}}");
    logMsg("Websocket: sent initial controller_set message");
    return true;
  }
  delete websocketClient;
  websocketClient = nullptr;
  logMsg("Websocket: failed to connect");
  return false;
}

void yellowFlag(bool fromBle) {
  for (int i = 0; i < 4; ++i) {
    if(currentStatus != "suspended") return;
    showLamps(Lamp::Yellow, 5);
    delay(300);
    if(currentStatus != "suspended") return;
    showLamps(Lamp::Off, 0);
    delay(300);
  }
  if(currentStatus != "suspended") return;
  showLamps(Lamp::Yellow, 5);
}

void redFlag(bool fromBle) {
  for (int i = 0; i < 4; ++i) {
    if(currentStatus != "suspended") return;
    showLamps(Lamp::Red, 5);
    delay(300);
    if(currentStatus != "suspended") return;
    showLamps(Lamp::Off, 0);
    delay(300);
  }
  if(currentStatus != "suspended") return;
  showLamps(Lamp::Red, 5);
}

void finishRace(bool fromBle) {
  bool result = resultWaiting || (screenIs(Screen::Lap) && lap.finished);
  screenShow(Screen::FinishFlag);
  delay(1000);
  if (result) showLap();
  else screenShow(Screen::Finish);
}

void handleWebsocketEvent(String type, JsonDocument doc) {
  if (type == "update_event_status" && doc.containsKey("data")) {
    String data = doc["data"].as<String>();
    commandSetStatus(data); // nutzt die bestehende Logik für Statusänderungen und Bildsteuerung

    if (data == "prepare_for_start") {
      showLamps(Lamp::Off, 0);
    } else if (data == "starting") {
      delay(1000);
      for(int i=1; i < 6; i++) {
        showLamps(Lamp::Red, i);
        delay(900);
      }
    } else if (data == "running") {
      showLamps(Lamp::Green, 5);
    } else if (data == "suspended") {
      redFlag();
    } else if (data == "ended") {
      finishRace();
    } else {
      showLamps(Lamp::Off, 0);
    }
  } else if(type == "update_vsc_status") {
    String data = doc["data"].as<String>();
    if (data == "active") {
      commandSetStatus("suspended");
      yellowFlag();
    } else if (data == "off") {
      commandSetStatus("running");
      showLamps(Lamp::Green, 5);
    }
  } else if (type == "reset") {
    screenShow(Screen::Idle);
    commandSetStatus("idle");
  } else {
    #ifdef DEBUG
      logMsg("Unknown message type: %s", type.c_str());
    #endif
  }
}

void onMessageCallback(WebsocketsMessage message) {
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, message.data());
  if (error) {
    logMsg("Websocket: JSON deserialization failed: %s", error.c_str());
    return;
  }

  #ifdef DEBUG
    String _jsonDbg;
    serializeJsonPretty(doc, _jsonDbg);
    logMsg("Websocket: received message: %s", _jsonDbg.c_str());
  #endif

  if (doc.containsKey("type")) {
    handleWebsocketEvent(doc["type"].as<String>(), doc);
  } else {
    #ifdef DEBUG
      logMsg("Received message without 'type' key: %s", message.data().c_str());
    #endif
  }
}

void onEventsCallback(WebsocketsEvent event, String data) {
  if(event == WebsocketsEvent::ConnectionOpened) {
      logMsg("Websocket: connected");
  } else if(event == WebsocketsEvent::ConnectionClosed) {
    logMsg("Websocket: connection closed");
    delete websocketClient;
    websocketClient = nullptr;
  } else if(event == WebsocketsEvent::GotPing) {
    if (websocketClient) websocketClient->pong();
  } else if(event == WebsocketsEvent::GotPong) {
    #ifdef DEBUG
      logMsg("Websocket: got a pong!");
    #endif
  }
}
