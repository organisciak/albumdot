#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "album_render.h"
#include "album_settings.h"
#include "album_testpattern.h"
#include "art.h"
#include "config.h"
#include "led_output.h"
#include "net.h"

// Everything the device is, in one place.
//
// Held together here rather than as loose globals so that applying a
// settings change has exactly one implementation. Settings arrive from
// several directions (web UI, stored config at boot, future MQTT) and each
// change may or may not require rebuilding the map, restarting the LED
// buses, or reconnecting WiFi. Working that out per call site is how a
// device ends up needing a reboot to change a slider.

namespace album {

class App {
 public:
  bool begin();

  /** Render and push one frame. Returns false if it was skipped because the
   *  previous frame is still clocking out (or an OTA update is writing). */
  bool renderFrame();

  /** Networking + deferred housekeeping (net restart, reboot). Every loop. */
  void loop();

  /**
   * Adopt `next`, doing whatever teardown and restart it implies, then
   * persist. `err` describes any part that failed; the settings are applied
   * regardless so the device does not end up in a state the UI cannot see.
   *
   * Safe to call from the web (AsyncTCP) task: display changes are applied
   * under the state mutex, and anything that would cut the caller's own
   * connection — a WiFi reconnect, a reboot — is deferred to the main loop
   * so the HTTP response gets out first.
   */
  bool applySettings(const Settings& next, String& err);

  /** Reboot shortly, after in-flight responses have flushed. */
  void requestReboot() { rebootAtMs_ = millis() + 600; }

  /** OTA in progress: renderFrame() idles so flash writes and the LED DMA
   *  are not interleaved. */
  void setUpdating(bool u) { updating_ = u; }
  bool updating() const { return updating_; }

  /** Re-derez the cached original with current settings. */
  bool reprocessArt(String& err) { return art_.reprocess(settings_, err); }

  /** Outputs the LED driver actually created (vs. what the map asked for). */
  int driverOutputCount() const { return leds_.outputCount(); }

  Settings& settings() { return settings_; }
  const Settings& settings() const { return settings_; }
  const XYMap& map() const { return map_; }
  ArtStore& art() { return art_; }
  Net& net() { return net_; }
  const RenderStats& stats() const { return stats_; }
  float fps() const { return fps_; }
  uint32_t frameCounter() const { return frameCounter_; }

  TestPattern testPattern() const { return testPattern_; }
  void setTestPattern(TestPattern p) { testPattern_ = p; }

  /** The 24x24 image currently being displayed, artwork or test pattern.
   *  `dst` must hold kArtBytes. Used by the web preview. */
  void copyDisplayedImage(uint8_t* dst) const;

 private:
  bool rebuildOutputs(String& err);

  // Guards everything renderFrame() touches (map, renderer, LED buses,
  // settings) against the web task rebuilding them mid-frame. Held only for
  // the microseconds a frame takes to compose; contention is rare.
  mutable SemaphoreHandle_t mutex_ = nullptr;

  // Deferred actions: 0 = none. Set by the web task, fired from loop().
  volatile uint32_t netRestartAtMs_ = 0;
  volatile uint32_t rebootAtMs_ = 0;
  volatile bool updating_ = false;

  Settings settings_;
  SettingsStore store_;
  XYMap map_;
  Renderer renderer_;
  LedOutput leds_;
  ArtStore art_;
  Net net_;

  TestPattern testPattern_ = TestPattern::None;
  RenderStats stats_;
  uint32_t frameCounter_ = 0;
  uint32_t lastFpsMs_ = 0;
  uint32_t framesSinceFps_ = 0;
  float fps_ = 0;

  uint8_t image_[kArtBytes] = {0};
  uint8_t wire_[kMaxLeds * 3] = {0};
};

}  // namespace album
