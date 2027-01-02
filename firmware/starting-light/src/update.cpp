#include "update.h"

#include <Preferences.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_ota_ops.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "network.h"
#include "remote.h"
#include "signing_key.h"

#define RELEASES "https://github.com/endorfin/racing-club-starting-light/releases"
// Starting lights in the field ask for these names; renaming one strands them.
#define APP_FILE "starting-light.bin"
#define SIGNATURE_FILE "starting-light.sig"
#define SIGNED_AS "racing-club-starting-light"

#define TRIAL_KEEP_MS (60 * 1000UL)
#define TRIAL_END_MS (300 * 1000UL)
#define FIRST_LOOK_MS (30 * 1000)
#define LOOK_MS (24 * 60 * 60 * 1000)
#define RETRY_MS (60 * 60 * 1000)
#define BUSY_MS (60 * 1000)
#define NETWORK_MS (5 * 1000)
#define TRIES 3

enum State { IDLE, LOADING, RESTARTING, FAILED };

static const char *running;
static TaskHandle_t worker;
static char available[16];
static char abandoned[16];
static volatile int progress;
static volatile State state;
static bool trial;
static volatile bool quiet = true;
static volatile bool cancelled;

// The bootloader keeps a new version on probation until updateLoop() accepts it.
extern "C" bool verifyRollbackLater() { return true; }

static bool newer(const char *offered, const char *current) {
  int a[3], b[3];
  if (sscanf(offered, "%d.%d.%d", &a[0], &a[1], &a[2]) != 3) return false;
  if (sscanf(current, "%d.%d.%d", &b[0], &b[1], &b[2]) != 3) return false;
  for (int i = 0; i < 3; i++) {
    if (a[i] != b[i]) return a[i] > b[i];
  }
  return false;
}

// GitHub answers with a long redirect, which the default buffers cannot send on.
static esp_http_client_config_t requestTo(const char *url) {
  esp_http_client_config_t request = {};
  request.url = url;
  request.crt_bundle_attach = esp_crt_bundle_attach;
  request.timeout_ms = 15000;
  request.buffer_size = 2048;
  request.buffer_size_tx = 2048;
  return request;
}

struct Small {
  uint8_t data[160];
  size_t length;
};

static esp_err_t collect(esp_http_client_event_t *event) {
  Small *into = (Small *)event->user_data;
  if (event->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
  if (esp_http_client_get_status_code(event->client) != 200) return ESP_OK;
  size_t space = sizeof into->data - into->length;
  size_t taken = (size_t)event->data_len < space ? event->data_len : space;
  memcpy(into->data + into->length, event->data, taken);
  into->length += taken;
  return ESP_OK;
}

static bool fetch(const char *url, Small &into) {
  into.length = 0;
  esp_http_client_config_t request = requestTo(url);
  request.event_handler = collect;
  request.user_data = &into;
  esp_http_client_handle_t client = esp_http_client_init(&request);
  esp_err_t result = esp_http_client_perform(client);
  int answer = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  return result == ESP_OK && answer == 200;
}

static bool look() {
  Small answer;
  if (!fetch(RELEASES "/latest/download/version.txt", answer)) return false;
  char text[sizeof available] = "";
  size_t length = answer.length < sizeof text - 1 ? answer.length : sizeof text - 1;
  memcpy(text, answer.data, length);
  text[strcspn(text, "\r\n")] = 0;
  printf("latest version: %s\r\n", text);
  if (!newer(text, running)) text[0] = 0;
  if (strcmp(text, available) != 0) state = text[0] && strcmp(text, abandoned) == 0 ? FAILED : IDLE;
  strlcpy(available, text, sizeof available);
  return true;
}

struct Download {
  esp_ota_handle_t ota;
  mbedtls_sha256_context hash;
  size_t received;
  bool broken;
};

static esp_err_t keep(esp_http_client_event_t *event) {
  Download *download = (Download *)event->user_data;
  if (event->event_id != HTTP_EVENT_ON_DATA || download->broken) return ESP_OK;
  if (cancelled) {
    esp_http_client_cancel_request(event->client);
    return ESP_FAIL;
  }
  if (esp_http_client_get_status_code(event->client) != 200) return ESP_OK;
  const uint8_t *data = (const uint8_t *)event->data;
  if (esp_ota_write(download->ota, data, event->data_len) != ESP_OK) {
    download->broken = true;
    return ESP_FAIL;
  }
  mbedtls_sha256_update(&download->hash, data, event->data_len);
  download->received += event->data_len;
  int64_t size = esp_http_client_get_content_length(event->client);
  if (size > 0) progress = (int)(100LL * download->received / size);
  return ESP_OK;
}

// The signature covers name, version and checksum, so an old version cannot come back as a new one.
static bool signedByUs(const char *version, const uint8_t checksum[32], const Small &signature) {
  char message[sizeof SIGNED_AS + 16 + 64 + 2];
  int length = snprintf(message, sizeof message, SIGNED_AS " %s ", version);
  if (length < 0 || length + 64 >= (int)sizeof message) return false;
  for (int i = 0; i < 32; i++) length += snprintf(message + length, 3, "%02x", checksum[i]);
  uint8_t digest[32];
  mbedtls_sha256((const uint8_t *)message, length, digest, 0);
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  bool valid = mbedtls_pk_parse_public_key(&key, (const uint8_t *)SIGNING_KEY, sizeof SIGNING_KEY) == 0 &&
               mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, digest, sizeof digest, signature.data, signature.length) == 0;
  mbedtls_pk_free(&key);
  return valid;
}

enum Outcome { DONE, LOST, REFUSED, CANCELLED };

static Outcome load(const char *version) {
  char url[160];
  Small signature;
  snprintf(url, sizeof url, RELEASES "/download/v%s/" SIGNATURE_FILE, version);
  if (!fetch(url, signature) || signature.length == 0) return cancelled ? CANCELLED : LOST;

  const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
  Download download = {};
  if (!target || esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &download.ota) != ESP_OK) return REFUSED;
  mbedtls_sha256_init(&download.hash);
  mbedtls_sha256_starts(&download.hash, 0);

  snprintf(url, sizeof url, RELEASES "/download/v%s/" APP_FILE, version);
  esp_http_client_config_t request = requestTo(url);
  request.event_handler = keep;
  request.user_data = &download;
  esp_http_client_handle_t client = esp_http_client_init(&request);
  esp_err_t result = esp_http_client_perform(client);
  int answer = esp_http_client_get_status_code(client);
  bool whole = esp_http_client_is_complete_data_received(client);
  esp_http_client_cleanup(client);

  uint8_t checksum[32];
  mbedtls_sha256_finish(&download.hash, checksum);
  mbedtls_sha256_free(&download.hash);
  if (cancelled || result != ESP_OK || answer != 200 || !whole || download.broken) {
    esp_ota_abort(download.ota);
    if (cancelled) return CANCELLED;
    return download.broken ? REFUSED : LOST;
  }
  if (esp_ota_end(download.ota) != ESP_OK || !signedByUs(version, checksum, signature)) return REFUSED;
  if (cancelled) return CANCELLED;
  return esp_ota_set_boot_partition(target) == ESP_OK ? DONE : REFUSED;
}

static void remember(const char *version) {
  Preferences store;
  store.begin("update", false);
  store.putString("tried", version);
  store.end();
}

static void install() {
  // The version on offer may be a day old by now.
  look();
  if (!available[0]) {
    state = IDLE;
    return;
  }
  char version[sizeof available];
  strlcpy(version, available, sizeof version);
  progress = 0;
  state = LOADING;
  vTaskDelay(pdMS_TO_TICKS(500));
  Outcome outcome = load(version);
  for (int tries = 1; tries < TRIES && outcome == LOST; tries++) {
    printf("update: download broke off, again\r\n");
    vTaskDelay(pdMS_TO_TICKS(2000));
    outcome = load(version);
  }
  printf("update to %s: %s\r\n", version, outcome == DONE ? "installed" : outcome == LOST ? "lost" : outcome == CANCELLED ? "cancelled" : "refused");
  if (outcome != DONE) {
    state = outcome == CANCELLED ? IDLE : FAILED;
    return;
  }
  remember(version);
  do {
    state = LOADING;
    while (!quiet) vTaskDelay(pdMS_TO_TICKS(500));
    state = RESTARTING;
    vTaskDelay(pdMS_TO_TICKS(1000));
  } while (!quiet);
  esp_restart();
}

static void work(void *unused) {
  uint32_t wait = FIRST_LOOK_MS;
  for (;;) {
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait))) {
      remotePause(true);
      install();
      remotePause(false);
    } else if (!networkConnected()) {
      wait = NETWORK_MS;
    } else if (!quiet) {
      wait = BUSY_MS;
    } else {
      remotePause(true);
      wait = look() ? LOOK_MS : RETRY_MS;
      remotePause(false);
    }
  }
}

static void startTrial() {
  const esp_partition_t *partition = esp_ota_get_running_partition();
  esp_ota_img_states_t found;
  if (esp_ota_get_state_partition(partition, &found) != ESP_OK) {
    // Flashed over USB: without an entry of its own the first update could not be taken back.
    if (esp_ota_set_boot_partition(partition) == ESP_OK) esp_ota_mark_app_valid_cancel_rollback();
    return;
  }
  trial = found == ESP_OTA_IMG_PENDING_VERIFY;
}

static void readAbandoned() {
  Preferences store;
  store.begin("update", false);
  String tried = store.getString("tried", "");
  // On trial it has to stay: after going back, the old version would install this one again and again.
  if (tried == running && !trial) {
    store.remove("tried");
    tried = "";
  }
  store.end();
  strlcpy(abandoned, tried.c_str(), sizeof abandoned);
}

void updateBegin(const char *version) {
  running = version;
  startTrial();
  readAbandoned();
  // Above the priority of the loop, a secure connection would stall the lights for seconds.
  xTaskCreate(work, "update", 8192, NULL, 1, &worker);
}

// A new version that reaches the WLAN can be updated again, so it may stay.
void updateLoop(bool idle) {
  quiet = idle;
  if (!trial) return;
  uint32_t up = millis();
  if (networkConnected() && up > TRIAL_KEEP_MS) {
    printf("update: keeping %s\r\n", running);
    esp_ota_mark_app_valid_cancel_rollback();
    trial = false;
    readAbandoned();
  } else if (up > TRIAL_END_MS) {
    printf("update: %s does not reach the WLAN, going back\r\n", running);
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
}

bool updateInstall() {
  if (!quiet || !available[0] || state == LOADING || state == RESTARTING) return false;
  progress = 0;
  cancelled = false;
  state = LOADING;
  xTaskNotifyGive(worker);
  return true;
}

void updateCancel() {
  cancelled = true;
  quiet = false;
}
const char *updateOffer() { return state == IDLE && !trial && networkConnected() ? available : ""; }
bool updateFailed() { return state == FAILED; }
bool updateRestarting() { return state == RESTARTING; }
int updateProgress() { return progress; }
bool updateBusy() { return state == LOADING || state == RESTARTING; }

void updateDescribe(JsonObject status) {
  static const char *const names[] = {"offered", "loading", "restarting", "failed"};
  if (!available[0]) return;
  JsonObject update = status["update"].to<JsonObject>();
  update["version"] = (const char *)available;
  update["state"] = names[state];
  update["progress"] = (int)progress;
}
