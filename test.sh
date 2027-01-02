#!/usr/bin/env bash
# ./test.sh    checks the light patterns and the remote rules, draws the lights, laps and update screens into build/test; needs no board
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build/test
c++ -std=c++17 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined test/test.cpp firmware/starting-light/src/{lights,text,fonts,update_screen,lap_screen,version_badge,remote_rules}.cpp -o build/test/test
build/test/test build/test
