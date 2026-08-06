#pragma once

#include <cstdint>

#include "album_geometry.h"
#include "album_settings.h"

// Physical LED output: up to three WS2812B chains on runtime-chosen pins.
//
// WHY NEOPIXELBUS AND NOT FASTLED
//
// DESIGN.md named FastLED, but FastLED takes the data pin as a template
// parameter — the pin has to be a compile-time constant. Every pin here is a
// setting (three boards with three pinouts, and a breadboard that gets
// rewired), so that would mean a reflash per change. NeoPixelBus takes the
// pin as a constructor argument, which is the property that decides it.
//
// WHY NeoRgbFeature WHEN THE PANELS ARE GRB
//
// The library's colour order is baked into the feature type at compile time,
// so using NeoGrbFeature would make colour order another reflash-to-change
// constant. Instead the bus is told "write these three bytes in this order"
// and the permutation is applied in software from Settings::colorOrder, so a
// strip that comes up with red and green swapped is fixed from the web UI.
//
// RMT CHANNELS ARE NOT PINS
//
// The GPIO matrix routes an RMT signal to almost any pin, so pin choice is
// nearly free. The number of chains that can clock *simultaneously* is not:
// ESP32-C3 has 2 TX-capable RMT channels, S3 has 4. Configuring more outputs
// than channels does not error — the driver shares a channel and serialises,
// which costs frame time and buys no parallelism. ALBUM_RMT_TX_CHANNELS caps
// what this class will instantiate.

namespace album {

class LedOutput {
 public:
  ~LedOutput();

  /**
   * Allocate and start the chains described by `map`. Safe to call again
   * after a settings change; the previous buses are torn down first.
   * Returns false if the map is invalid or an allocation fails.
   */
  bool begin(const PanelMap& panels, const XYMap& map);

  /** Release every bus. Called by begin() and the destructor. */
  void end();

  /**
   * Push one frame. `wire` is ledCount*3 bytes in FINAL form: brightness
   * applied, gamma applied, power-limited, and already permuted into the
   * strip's channel order. This function does no colour maths — everything
   * that decides what a pixel looks like lives in the renderer, so there is
   * exactly one place to look when a colour is wrong.
   */
  void show(const uint8_t* wire, int ledCount);

  /** True when every bus has finished clocking out the previous frame. */
  bool ready() const;

  int outputCount() const { return outputCount_; }
  int ledCount() const { return ledCount_; }

  /** Number of chains the silicon can drive simultaneously. */
  static int maxParallelOutputs();

 private:
  struct Chain;                   // one bus + its slice of the index space
  Chain* chains_[kMaxOutputs] = {nullptr, nullptr, nullptr};
  int outputCount_ = 0;
  int ledCount_ = 0;
};

}  // namespace album
