# Startampel

Eine Startampel für den [Carrera Hybrid Racing Club](https://carrera-hybrid-racing-club.de): ein ESP32-C6 mit kleinem Display, der Countdown, Start, Flaggen, Rundenzeiten, Platz und Zieldurchfahrt zeigt. Der Racing Club steuert sie per Bluetooth.

![Startampel mit fünf und mit vier Lampen, gelbe Flagge, Bestzeit, Platz, Ergebnis im Ziel, Frühstart, Leerlauf und Update](docs/screens.png)

## Was du brauchst

- einen ESP32-C6 mit 1,47"-Display (ST7789, 172 × 320) und SD-Kartenslot, zum Beispiel den Waveshare ESP32-C6-LCD-1.47
- für Werbebilder eine SD-Karte, FAT32 formatiert
- ein USB-Kabel, das auch Daten überträgt
- einen Computer mit Chrome oder Edge, nur zum Aufspielen

## Einrichten

### 1. Firmware aufspielen

1. Schließ den ESP per USB an und öffne **[die Seite zum Aufspielen](https://endorfin.github.io/racing-club-starting-light/)** in Chrome oder Edge.
2. Klick auf „Aufspielen“ und wähl den ESP im Fenster des Browsers aus.

War schon eine Startampel drauf, bleiben WLAN und Einstellungen erhalten.

### 2. Mit dem WLAN verbinden

Nach dem Aufspielen fragt die Seite nach deinem WLAN und dem Kennwort. Klick auf „Verbinden“, die Startampel bekommt die Daten über das USB-Kabel.

Erscheint das Formular nicht, geht es über das WLAN der Startampel:

1. Die Seite zeigt dir Name und Kennwort eines WLANs, das die Startampel geöffnet hat. Verbinde dich damit.
2. Öffne die Einrichtung unter <http://192.168.4.1>.
3. Klick neben „WLAN“ auf „Suchen“, wähl dein WLAN, trag das Kennwort ein und klick auf „Speichern und neu starten“.

WLAN und SmartRace-WebSocket lassen sich auch im Racing Club unter Einstellungen → Geräte & Verbindungen per Bluetooth eintragen.

### 3. Werbebilder (wenn du magst)

Ampel, Flaggen und Hinweise stecken in der Firmware, die Startampel läuft auch ohne SD-Karte. Für Werbebilder im Leerlauf lad sie auf der Seite zum Aufspielen, entpack sie auf die SD-Karte, steck sie ein und zieh kurz den Strom.

Im Ordner `sponsor/` liegen Werbebanner, die sich nach 30 Sekunden ohne Rennen abwechseln. Wie viele Sekunden jedes stehen bleibt, stellst du ein (3 bis 300, sonst 10). Eigene legst du als PNG (172 × 320) dazu, nicht gewünschte löschst du.

## Die Seite der Startampel

Steckt die Startampel noch am Computer, zeigt dir die Seite zum Aufspielen einen Knopf dafür. Sonst steht ihre Adresse in deinem Router unter `Starting-Light`.

Dort siehst du, ob SD-Karte, WLAN, SmartRace und Racing Club verbunden sind. Unter „Anzeige“ stellst du ein, auf welcher Seite der USB-Anschluss ist, die Helligkeit und den Bildwechsel; „Ampel testen“ spielt einmal den Start ab. Unter „Einstellungen“ trägst du WLAN und den SmartRace-WebSocket ein.

Die BOOT-Taste schaltet die Helligkeit in 10-%-Schritten weiter.

## Aktualisieren

Gibt es eine neue Version, installiert die Startampel sie im Leerlauf selbst, statt Werbebilder zu zeigen. Vorher kündigt sie es 10 Sekunden lang an; drückst du dabei BOOT, wartet sie bis zum nächsten Einschalten. Das Update dauert etwa eine Minute, die Startampel zeigt den Fortschritt. WLAN und Einstellungen bleiben erhalten.

Beginnt währenddessen ein Rennen, bricht sie ab und versucht es im nächsten Leerlauf wieder. Schlägt ein Update fehl, läuft die alte Version weiter. Auf der Seite der Startampel kannst du es auch selbst starten.

Läuft die neue Version nicht richtig, kehrt die Startampel zur alten zurück.

Alle Versionen stehen unter [Releases](https://github.com/endorfin/racing-club-starting-light/releases).

## Wenn etwas nicht geht

| Anzeige                         | Was hilft                                                                                                 |
| ------------------------------- | --------------------------------------------------------------------------------------------------------- |
| „SmartRace nicht erreichbar“    | Prüf, ob SmartRace läuft und die Adresse des WebSockets stimmt.                                           |
| Seite nicht erreichbar          | Findet die Startampel 30 Sekunden lang kein WLAN, öffnet sie wieder das Einrichtungs-WLAN aus Schritt 2. |

Ohne die Seite geht es auch mit dem [esptool](https://espressif.github.io/esptool-js/): [`starting-light-setup.bin`](https://github.com/endorfin/racing-club-starting-light/releases/latest/download/starting-light-setup.bin) an Adresse `0x0` aufspielen. Das löscht WLAN und Einstellungen.

Andere Probleme melde bitte als [Issue](https://github.com/endorfin/racing-club-starting-light/issues).

## Bluetooth

Gerätename `Starting-Light`, Nordic-UART-Schema mit eigener UUID-Variante:

|                  | UUID                                   |
| ---------------- | -------------------------------------- |
| Service          | `6E400001-B5A3-F393-E0A9-E50E24DCCA9F` |
| RX (Write)       | `6E400002-B5A3-F393-E0A9-E50E24DCCA9F` |
| TX (Read/Notify) | `6E400003-B5A3-F393-E0A9-E50E24DCCA9F` |

| Kommando                         | Wirkung                                                                      |
| -------------------------------- | ---------------------------------------------------------------------------- |
| `CMD_GET_CONFIG`                 | Konfiguration abfragen                                                       |
| `CMD_GET_WIFI`                   | WLAN-Name und Kennwort abfragen                                              |
| `CMD_SET_WIFI:<ssid>,<password>` | WLAN setzen                                                                  |
| `CMD_GET_WEBSOCKET_SERVER`       | WebSocket-Server abfragen                                                    |
| `CMD_SET_WEBSOCKET_SERVER:<url>` | WebSocket-Server setzen                                                      |
| `CMD_PAIR_REMOTE`                | Steuerung übers Internet einschalten, Antwort `MSG_PAIR_REMOTE:<Adresse>,<Schlüssel>` |
| `CMD_FORGET_REMOTE`              | Steuerung übers Internet ausschalten, Adresse und Schlüssel verwerfen        |
| `CMD_SAVE_SETTINGS`              | Einstellungen speichern                                                      |
| `CMD_REBOOT`                     | Neu starten                                                                  |
| `CMD_GET_MAC`                    | Bluetooth-Adresse abfragen                                                   |
| `CMD_GET_VERSION`                | Version abfragen                                                             |
| `CMD_STATUS_SET:<status>`        | `idle`, `prepare_for_start`, `starting`, `running`, `suspended` oder `ended` |
| `CMD_COUNTDOWN_SET:<pattern>`    | Lampen setzen, 7-stelliges Muster, z. B. `1111100`                           |
| `CMD_SET_LAMPS:<4\|5>`            | `4` = Ampel des CHOST: Rot, Rot, Gelb, Grün, jede bleibt an; `5` = fünf in einer Farbe; `idle` stellt auf `5` |
| `CMD_FALSE_START`                | Frühstart zeigen                                                             |
| `CMD_LAP:<Runde>⇥<Runden>⇥<Zeit>⇥<Hinweis>⇥<Bestzeit>⇥<Platz>⇥<Trend>⇥<Ziel>` | Rundenzeit zeigen, nach 2 Sekunden den Platz; `⇥` ist ein Tabulator. Runden und Platz `0` = ohne, Bestzeit und Ziel `0` oder `1`, Trend `1` = gewonnen, `-1` = verloren; Zeit bis 12, Hinweis bis 16 Byte, Hinweis in Großbuchstaben. Mit Ziel `1` erscheint es nach der Flagge von `CMD_FINISH_RACE` |
| `CMD_SET_ROTATION:<0\|1>`        | Display um 180° drehen, `1` = USB-Anschluss rechts                           |
| `CMD_SET_INTERVAL:<3–300>`       | Sekunden bis zum nächsten Werbebild                                          |
| `CMD_SET_IDLE`                   | Zurück in den Ruhezustand                                                    |
| `CMD_YELLOW_FLAG`                | Gelbe Flagge (im Status `suspended`)                                         |
| `CMD_RED_FLAG`                   | Rote Flagge (im Status `suspended`)                                          |
| `CMD_FINISH_RACE`                | Zieldurchfahrt zeigen                                                        |

Mit WLAN und SmartRace-WebSocket folgt die Startampel zusätzlich der Startsequenz von SmartRace, Safety-Car, Rennende und Reset. Reißt die Verbindung ab, versucht sie es alle 10 Sekunden neu.

## Steuerung übers Internet

Nach `CMD_PAIR_REMOTE` über Bluetooth verbindet sich die Startampel mit dem Broker `wss://mqtt.carrera-hybrid-racing-club.de`, vorher nie. Anmeldung und Topics beschreibt das README des Brokers. Jeder Browser mit Adresse und Schlüssel darf sie steuern; `CMD_FORGET_REMOTE` sperrt alle aus.

| Topic                         | Inhalt                                                                                   |
| ----------------------------- | ---------------------------------------------------------------------------------------- |
| `chost/<Adresse>/status`      | `{"online":true,"kind":"starting-light","version":"…"}`, bleibt liegen                   |
| `chost/<Adresse>/req/<UUID>`  | `{"id":"…","key":"…","command":"CMD_…"}`                                                  |
| `chost/<Adresse>/res/<UUID>`  | `{"id":"…","message":"MSG_…"}` oder `{"id":"…","error":"key"}`, `"refused"`, `"busy"`     |

Erlaubt sind nur `CMD_STATUS_SET`, `CMD_COUNTDOWN_SET`, `CMD_SET_LAMPS`, `CMD_LAP`, `CMD_SET_IDLE`, `CMD_YELLOW_FLAG`, `CMD_RED_FLAG`, `CMD_FINISH_RACE`, `CMD_FALSE_START`, `CMD_GET_VERSION` und `CMD_PING`. Einstellungen und WLAN-Kennwort gibt es nur über Bluetooth.

Nach einem Befehl ist die Startampel 60 Sekunden lang nicht über Bluetooth zu finden, weil beide sich die Antenne teilen. Wer verbunden bleiben will, schickt öfter `CMD_PING`. Während sie nach einem Update sucht oder eines lädt, ist sie kurz offline.

## Entwickeln

### Aufbau

| Datei                                   | Aufgabe                                                   |
| --------------------------------------- | --------------------------------------------------------- |
| `firmware/starting-light/*.ino`         | Anzeige, Bluetooth, WebSocket                             |
| `firmware/starting-light/src/lights.*`  | Zeichnet die Lampen                                       |
| `firmware/starting-light/src/lap_screen.*` | Zeichnet Rundenzeit und Platz                         |
| `firmware/starting-light/src/text.*`    | Schrift und Flächen; `fonts.*` erzeugt `tools/fonts.py`   |
| `firmware/starting-light/src/screens.*` | Alle Bildschirme, die übrigen aus `pictures/`             |
| `firmware/starting-light/src/network.*` | WLAN, Einrichtungs-WLAN, WLAN über das USB-Kabel          |
| `firmware/starting-light/src/remote.*`  | Steuerung übers Internet, `remote_rules.*` prüft Befehle und Schlüssel |
| `firmware/starting-light/src/web.*`     | Die Seite des Geräts und ihre API, Quelle in `page.html`  |
| `firmware/starting-light/src/update.*`  | Updates übers WLAN, Signaturprüfung, Rückfall             |
| `firmware/starting-light/partitions.csv`| Speicheraufteilung, endgültig (siehe unten)               |
| `firmware/signing-key.pub.pem`          | Öffentlicher Schlüssel, steckt in jeder Firmware          |
| `site/`                                 | Seite zum Aufspielen                                      |
| `version.txt`                           | Version, setzt `release.sh`                               |

### Bauen und per USB aufspielen

```bash
./build.sh
esptool.py --chip esp32c6 write_flash 0x0 dist/starting-light-setup.bin
```

Braucht `arduino-cli`. Core- und Bibliotheksversionen stehen fest in `build.sh`. Es erzeugt aus `page.html`, `pictures/` und dem öffentlichen Schlüssel die Header `src/page.h`, `src/pictures.h` und `src/signing_key.h`; ohne `build.sh` baut der Sketch nicht.

`./test.sh` prüft Ampelmuster und Rundendaten und zeichnet alle Bildschirme nach `build/test/`, ohne Board.

`node firmware/preview.mjs` zeigt die Seite des Geräts ohne Gerät unter <http://127.0.0.1:4752>, `?state=wifi`, `update`, `loading`, `failed`, `card`, `race`, `down` wählen Zustände.

### Veröffentlichen

```bash
./release.sh --dry-run 3.0.0                 # nur bauen und signieren
./release.sh 3.1.0 "Was ist neu, ein Satz"   # bauen, signieren, veröffentlichen
```

Vorher müssen die Firmware und danach in einem eigenen Push `version.txt` auf `main` sein. Gehen beide in einem Push hoch, veröffentlicht GitHub Pages den Commit nur einmal und die Webseite behält die alte Firmware. Das Skript bricht ab, wenn die Version nicht neuer ist als die letzte oder der Schlüssel nicht zu `firmware/signing-key.pub.pem` passt.

Je Release entstehen fünf Dateien. Die Namen der Updates stehen fest in jeder ausgelieferten Firmware und dürfen sich nicht ändern:

| Datei                       | Wofür                                                                                     |
| --------------------------- | ----------------------------------------------------------------------------------------- |
| `version.txt`               | Danach fragt jede Startampel 30 Sekunden nach dem Start und dann täglich                  |
| `starting-light.bin`        | Das Update übers WLAN                                                                     |
| `starting-light.sig`        | Signatur über `racing-club-starting-light <Version> <SHA-256 der .bin>`                   |
| `starting-light-setup.bin`  | Erstes Aufspielen per USB ab `0x0`, ganz geschrieben löscht es WLAN und Einstellungen    |
| `starting-light-sdcard.zip` | Werbebilder für die SD-Karte                                                              |

Ein Release ist sofort für alle da. Zurückziehen hilft nur, wer noch nicht installiert hat: Eine ältere Version nimmt keine Startampel an. Ein Fehler braucht also eine neue, höhere Version.

### Signierschlüssel

`~/.config/racing-club-starting-light/signing-key.pem` (ECDSA P-256), nur auf dem Mac, nie im Repo und nie auf GitHub. **Geht er verloren, muss jede Startampel für ein Update ans USB-Kabel.** Eine Kopie gehört in den Passwortmanager. Ein anderer Ort geht über `STARTING_LIGHT_KEY`.

### So läuft ein Update

1. Nach 30 Sekunden Leerlauf kündigt die Startampel die neue Version an und installiert sie 10 Sekunden später, oder das Mitglied klickt auf ihrer Seite auf „Installieren“. Jeder Status außer `idle` bricht den Download ab; ist er schon fertig, wartet der Neustart auf den nächsten Leerlauf. Nach einem Fehler oder Rückfall startet diese Version nicht noch einmal von selbst.
2. Die Startampel lädt in den freien der beiden Speicherplätze, bei Abbruch bis zu dreimal. Sie nimmt nur an, was mit unserem Schlüssel signiert und neuer ist.
3. Nach dem Neustart läuft die neue Version auf Probe. Erreicht sie das WLAN und läuft eine Minute, bleibt sie. Stürzt sie ab oder findet sie fünf Minuten kein WLAN, kommt die alte zurück.

Bootloader und `partitions.csv` lassen sich übers WLAN nicht ändern. Wer sie anfasst, braucht für jede ausgelieferte Startampel ein USB-Kabel. Ein App-Platz hat 1,875 MB.

### Seite zum Aufspielen

`site/flash.js` hängt an dieser Firmware: an den Adressen aus `partitions.csv` (WLAN und Einstellungen liegen bei `0x9000`–`0xE000`), an den Logzeilen `SETUP: join "…" with password …` und `ONLINE http://…` und an der Einrichtung über USB:

- Die Seite schickt eine Zeile `CONFIG {"ssid":…,"password":…}`.
- Die Startampel antwortet mit `CONFIG: trying` und probiert das WLAN bis zu 30 Sekunden. Kommt sie hinein, speichert sie, meldet `CONFIG: saved` und startet neu. Sonst bleibt alles beim Alten und sie meldet `CONFIG: failed network`, `password` oder `other`.

Jedes Release und jeder Push auf `main` unter `site/` stellt die Seite mit der neuesten Firmware neu bereit.

### API der Seite

Nur über die IP-Adresse des Geräts, `POST` nur mit `Content-Type: application/json`.

| Anfrage         | Wirkung                                                               |
| --------------- | --------------------------------------------------------------------- |
| `GET /status`   | Zustand, Version, Einstellungen, `update` nur wenn es eins gibt       |
| `POST /display` | `rotated`, `brightness` (10–100), `interval` (3–300); gilt sofort und bleibt gespeichert  |
| `POST /test`    | spielt einmal den Start ab                                            |
| `POST /config`  | `ssid`, `password`, `websocket`; speichert und startet neu            |
| `POST /scan`    | sucht nach WLANs, `[{ssid, rssi, secure}]`, das stärkste zuerst       |
| `POST /update`  | installiert die angebotene Version                                    |

## Herkunft

Die Startampel stammt aus [RaceCollection](https://github.com/MJPees/RaceCollection) von Marc Pees und steht wie dort unter der [MIT-Lizenz](LICENSE).
