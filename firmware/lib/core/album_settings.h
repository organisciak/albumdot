#pragma once
#include <cstdint>

#include "album_color.h"
#include "album_derez.h"
#include "album_geometry.h"
#include "album_power.h"

// Everything the device remembers across a reboot, in one plain struct.
// Kept in lib/core (no Arduino types) so the native harness can round-trip it
// and so persistence stays a src/ concern — see src/store.h.

namespace album {

#ifndef ALBUM_HOSTNAME
#define ALBUM_HOSTNAME "album"
#endif

constexpr int kMaxStr = 48;

struct Settings {
  // --- identity ---
  char hostname[kMaxStr] = ALBUM_HOSTNAME;  // reachable at <hostname>.local

  // --- wifi ---
  char ssid[kMaxStr] = "";
  char psk[kMaxStr] = "";

  // --- display ---
  PanelMap panels;
  char colorOrder[4] = "GRB";  // WS2812B wire order; matches the WLED config
  float brightness = 1.0f;     // user-facing master, applied before gamma
  ColorPost post;
  PowerConfig power;

  // --- art ---
  char derezAlgorithm[24] = "box";
  CropMode cropMode = CropMode::Fill;
  CropRect manualCrop;

  DerezOptions derezOptions() const {
    DerezOptions o;
    o.cropMode = cropMode;
    o.manualCrop = manualCrop;
    o.post = post;
    return o;
  }
};

/**
 * Defaults for this board: the compiled-in pin set, the bottom-up column
 * wiring, and the conservative USB-pass-through power budget.
 */
Settings defaultSettings();

/** Clamp anything a hand-edited config or a bad request could put out of
 *  range. Called after every load and every settings write, so the rest of
 *  the firmware may assume sane values. */
void sanitize(Settings& s);

}  // namespace album
