#!/usr/bin/env bash
# Build and run the lib/core host tests.
#
# lib/core is deliberately free of Arduino headers so it compiles with a plain
# host toolchain — the panel map, power limiter, colour post and derez
# pipeline can all be proven wrong here in a second rather than on a wall in a
# minute.
#
# The flags mirror the s3mini env in platformio.ini so defaultSettings() under
# test is the same one the device boots with. If they drift, the host tests
# stop saying anything about the real device.
set -euo pipefail

cd "$(dirname "$0")"
OUT=".build"
mkdir -p "$OUT"

c++ -std=gnu++17 -O1 -g -Wall -Wextra -Wno-unused-parameter \
    -DALBUM_PANEL_N=8 -DALBUM_PANELS_X=3 -DALBUM_PANELS_Y=3 \
    -DALBUM_HOSTNAME='"album"' \
    -DALBUM_RMT_TX_CHANNELS=3 \
    -DALBUM_PIN_LED0=1 -DALBUM_PIN_LED1=2 -DALBUM_PIN_LED2=3 \
    -DALBUM_SUPPLY_MA=850 -DALBUM_PER_LED_MA=55 \
    -DALBUM_IDLE_LED_MA=1.0 -DALBUM_ESP_MA=120 \
    -DALBUM_DEREZ_MAX_SRC=256 \
    -I../lib/core \
    test_core.cpp ../lib/core/*.cpp \
    -o "$OUT/test_core"

exec "$OUT/test_core"
