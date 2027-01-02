#!/usr/bin/env bash
# ./build.sh    builds into dist/: update, first install, pictures for the SD card, version.txt
set -euo pipefail
cd "$(dirname "$0")"

# A newer core may move the partitions or the bootloader; starting lights in the field depend on both.
CORE=esp32:esp32@3.3.4
LIBS=("ArduinoWebsockets@0.5.4" "ArduinoJson@7.4.3" "PNGdec@1.0.2")
APP_MAX=$((0x1e0000))

export ARDUINO_DIRECTORIES_USER="$PWD/.arduino"

sketch=firmware/starting-light
version=$(cat version.txt)

{
  printf 'static const char PAGE[] = R"page('
  cat "$sketch/page.html"
  printf ')page";\n'
} >"$sketch/src/page.h"
{
  printf 'static const char SIGNING_KEY[] =\n'
  sed 's/.*/  "&\\n"/' firmware/signing-key.pub.pem
  printf '  ;\n'
} >"$sketch/src/signing_key.h"

for picture in "$sketch"/pictures/*.png; do
  printf 'static const uint8_t PICTURE_%s[] = {\n' "$(basename "$picture" .png)"
  od -An -v -tx1 "$picture" | sed 's/  *\([0-9a-f][0-9a-f]\)/0x\1,/g'
  printf '};\n'
done >"$sketch/src/pictures.h"

if ! arduino-cli core list | grep -q "^esp32:esp32 *${CORE#*@} "; then
  arduino-cli core update-index >/dev/null
  arduino-cli core install "$CORE" >/dev/null
fi
for lib in "${LIBS[@]}"; do
  grep -qs "^version=${lib#*@}" ".arduino/libraries/${lib%@*}/library.properties" || arduino-cli lib install "$lib" >/dev/null
done
arduino-cli compile \
  --fqbn esp32:esp32:esp32c6:PartitionScheme=min_spiffs \
  --build-property "compiler.cpp.extra_flags=-DVERSION=\"$version\"" \
  --build-path build/firmware \
  "$sketch"

size=$(wc -c <build/firmware/starting-light.ino.bin)
[ "$size" -le "$APP_MAX" ] || { echo "$size bytes do not fit into the $APP_MAX of a partition" >&2; exit 1; }

rm -rf dist
mkdir dist
cp build/firmware/starting-light.ino.bin dist/starting-light.bin
cp build/firmware/starting-light.ino.merged.bin dist/starting-light-setup.bin
(cd sdcard && zip -qr ../dist/starting-light-sdcard.zip .)
echo "$version" >dist/version.txt
echo "version $version in dist/, $((size * 100 / APP_MAX)) % of a partition"
