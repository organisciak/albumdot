#pragma once

#include <ArduinoJson.h>

#include "album_settings.h"

// Settings serialisation and persistence.
//
// Stored in NVS rather than as a file on LittleFS, deliberately: `pio run -t
// uploadfs` rewrites the whole filesystem, and losing the WiFi credentials
// every time the web UI is redeployed would be its own small hell. NVS
// survives both filesystem and firmware flashes.

namespace album {

/**
 * Serialise into `doc`.
 *
 * `includeSecrets` gates the WiFi PSK. The web UI never needs it — it shows
 * whether a password is set, not what it is — so /api/state passes false and
 * only persistence passes true.
 */
void settingsToJson(const Settings& s, JsonObject doc, bool includeSecrets);

/**
 * Apply the fields present in `doc` on top of `s`, leaving absent fields
 * alone. Partial updates are the point: the UI PATCHes one slider without
 * having to round-trip and re-send everything, which would race with any
 * other change in flight.
 *
 * Always sanitises before returning. Returns true if anything changed.
 */
bool settingsFromJson(Settings& s, JsonObjectConst doc);

/** True when the change requires tearing down and restarting the LED buses. */
bool needsOutputRestart(const Settings& before, const Settings& after);

/** True when the change requires reconnecting the network. */
bool needsNetworkRestart(const Settings& before, const Settings& after);

class SettingsStore {
 public:
  /** Load from NVS, falling back to board defaults. Never fails: a corrupt
   *  or absent record yields defaults rather than a dead device. */
  Settings load();

  /** Persist. Returns false if NVS rejected the write. */
  bool save(const Settings& s);

  /** Forget everything, returning the device to first-boot state. */
  void clear();
};

}  // namespace album
