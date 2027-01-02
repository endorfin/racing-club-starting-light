#include "../firmware/starting-light/src/lap_screen.h"
#include "../firmware/starting-light/src/lights.h"
#include "../firmware/starting-light/src/remote_rules.h"
#include "../firmware/starting-light/src/update_screen.h"
#include "../firmware/starting-light/src/version_badge.h"

#include <stdio.h>
#include <string>
#include <string.h>

static int failures = 0;

static void check(bool right, const char *what) {
  if (right) return;
  printf("FAILED: %s\n", what);
  failures++;
}

static std::string read(const char *pattern, int count) {
  Lights lights;
  if (!lightsRead(pattern, count, lights)) return "invalid";
  std::string text;
  for (int i = 0; i < lights.count; i++) text += "-RYGB"[(int)lights.lamps[i]];
  return text;
}

template <typename Row> static void draw(const std::string &path, Row fill) {
  FILE *file = fopen(path.c_str(), "wb");
  fprintf(file, "P6 %d %d 255\n", PANEL_WIDTH, PANEL_HEIGHT);
  for (int y = 0; y < PANEL_HEIGHT; y++) {
    uint16_t row[PANEL_WIDTH];
    fill(y, row);
    for (uint16_t pixel : row) {
      int r = pixel >> 11, g = pixel >> 5 & 63, b = pixel & 31;
      fputc(r << 3 | r >> 2, file);
      fputc(g << 2 | g >> 4, file);
      fputc(b << 3 | b >> 2, file);
    }
  }
  fclose(file);
}

int main(int count, char **arguments) {
  check(read("0000000", 5) == "-----", "dark");
  check(read("1110000", 5) == "RRR--", "three red");
  check(read("1111110", 5) == "YYYYY", "yellow flag");
  check(read("1100010", 5) == "YY---", "two yellow");
  check(read("0000010", 5) == "GGGGG", "green");
  check(read("0000001", 5) == "BBBBB", "blue");
  check(read("0000000", 4) == "----", "CHOST dark");
  check(read("1000000", 4) == "R---", "CHOST first red");
  check(read("1100000", 4) == "RR--", "CHOST second red");
  check(read("1111110", 4) == "RRY-", "CHOST yellow");
  check(read("0000010", 4) == "RRYG", "CHOST green");
  check(read("11", 5) == "invalid", "too short");
  check(read("11x0000", 5) == "invalid", "not a digit");

  check(remoteAllows("CMD_COUNTDOWN_SET:1000000"), "remote may light the lamps");
  check(remoteAllows("CMD_LAP:3\t10\t7.123\t\t0\t2\t1\t0"), "remote may show a lap");
  check(remoteAllows("CMD_FINISH_RACE"), "remote may finish");
  check(!remoteAllows("CMD_GET_WIFI"), "remote gets no WLAN password");
  check(!remoteAllows("CMD_GET_CONFIG"), "remote gets no settings");
  check(!remoteAllows("CMD_PAIR_REMOTE"), "remote gets no key");
  check(!remoteAllows("CMD_SET_IDLE_X"), "remote needs the whole name");
  check(!remoteAllows(""), "remote needs a command");
  check(remoteSameKey("abc", "abc"), "right key");
  check(!remoteSameKey("abd", "abc") && !remoteSameKey("ab", "abc"), "wrong key");
  check(!remoteSameKey("", ""), "no key fits nothing");
  char client[REMOTE_UUID_LENGTH + 1];
  std::string uuid = "0f8fad5b-d9cb-469f-a165-70867728950e", topic = "chost/a/req/" + uuid;
  check(remoteClientOf(topic.c_str(), topic.size(), "chost/a", client) && uuid == client, "client of a request");
  check(!remoteClientOf(topic.c_str(), topic.size() - 1, "chost/a", client), "client cut off");
  check(!remoteClientOf(topic.c_str(), topic.size(), "chost/b", client), "request to another device");
  topic.back() = '/';
  check(!remoteClientOf(topic.c_str(), topic.size(), "chost/a", client), "no slash in a client");

  std::string into = count > 1 ? arguments[1] : ".";
  struct { const char *name, *pattern; int count; } scenes[] = {
      {"off", "0000000", 5}, {"red_1", "1000000", 5}, {"red_2", "1100000", 5}, {"red_3", "1110000", 5},
      {"red_4", "1111000", 5}, {"red_5", "1111100", 5}, {"yellow_5", "1111110", 5}, {"green_5", "0000010", 5},
      {"blue_5", "0000001", 5}, {"chost_0", "0000000", 4}, {"chost_1", "1000000", 4}, {"chost_2", "1100000", 4},
      {"chost_3", "1111110", 4}, {"chost_4", "0000010", 4}};
  for (auto &scene : scenes) {
    Lights lights;
    lightsRead(scene.pattern, scene.count, lights);
    draw(into + "/" + scene.name + ".ppm", [&](int y, uint16_t *row) { lightsRow(lights, y, row); });
  }
  UpdateView views[] = {{UpdateStage::Offer, 40, "3.12.10"}, {UpdateStage::Loading, 42, "3.2.0"},
                        {UpdateStage::Loading, 100, "3.2.0"}, {UpdateStage::Restarting, 100, "3.2.0"},
                        {UpdateStage::Failed, 0, "3.2.0"}};
  for (int i = 0; i < 5; i++) {
    draw(into + "/update_" + std::to_string(i) + ".ppm", [&](int y, uint16_t *row) { updateRow(views[i], y, row); });
  }

  LapView lap;
  check(lapRead("4\t10\t8,388\tBESTZEIT\t1\t12\t-1\t0", lap), "lap");
  check(lap.lap == 4 && lap.rounds == 10 && lap.best && lap.place == 12 && lap.trend == -1 && !lap.finished, "lap fields");
  check(!strcmp(lap.time, "8,388") && !strcmp(lap.note, "BESTZEIT") && !lap.placeShown, "lap texts");
  check(lapRead("1\t0\t8,388\t\t0\t0\t0\t0", lap), "lap without note and place");
  check(!lapRead("", lap), "empty lap");
  check(!lapRead("4\t10\t8,388\tBESTZEIT\t1\t2\t0", lap), "field missing");
  check(!lapRead("4\t10\t8,388\tBESTZEIT\t1\t2\t0\t0\t0", lap), "field too many");
  check(!lapRead("4\t10\t\tBESTZEIT\t1\t2\t0\t0", lap), "no time");
  check(!lapRead("4\t10\t1234567890123\t\t1\t2\t0\t0", lap), "time too long");
  check(!lapRead("4\t10\t8,388\t12345678901234567\t1\t2\t0\t0", lap), "note too long");
  check(!lapRead("x\t10\t8,388\t\t1\t2\t0\t0", lap), "lap not a number");
  check(!lapRead("4\t10\t8,388\t\t1\t2\t2\t0", lap), "unknown trend");

  const char *laps[] = {"3\t10\t8,912\t+0,524\t0\t2\t0\t0", "4\t10\t8,388\tBESTZEIT\t1\t1\t1\t0",
                        "5\t10\t1:02,417\t+54,029\t0\t12\t-1\t0", "10\t10\t11:27,4\tBESTE 8,388\t0\t1\t0\t1",
                        "11\t0\t12:38,612\tBESTE RUNDE\t0\t0\t0\t0"};
  for (int i = 0; i < 5; i++) {
    check(lapRead(laps[i], lap), laps[i]);
    for (bool place : {false, true}) {
      lap.placeShown = place;
      draw(into + "/lap_" + std::to_string(i) + (place ? "_place" : "_time") + ".ppm",
           [&](int y, uint16_t *row) { lapRow(lap, y, row); });
    }
  }
  for (const char *version : {"3.2.0", "3.12.10"}) {
    draw(into + "/version_" + version + ".ppm", [&](int y, uint16_t *row) {
      for (int x = 0; x < PANEL_WIDTH; x++) row[x] = 0xFFFF;
      versionBadgeRow(version, y, row);
    });
  }
  puts(failures ? "failed" : "ok");
  return failures > 0;
}
