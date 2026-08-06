#pragma once
#include <cstdint>

#include "album_color.h"
#include "album_geometry.h"
#include "album_power.h"
#include "album_settings.h"

// The pixel pipeline: 24x24 image framebuffer -> bytes on the wire.
//
// Deliberately in lib/core rather than next to the driver, so the whole
// colour and power path is host-testable. The driver's only job is to clock
// out the bytes this produces.
//
// ORDER OF OPERATIONS, AND WHY
//
//   image -> brightness -> gamma -> [power limit] -> channel order -> wire
//
// Brightness is applied BEFORE gamma so that halving it looks like halving
// perceived brightness, not like a gamma shift.
//
// Gamma is applied BEFORE the power estimate because gamma is what decides
// the duty cycle the LED actually runs at. Estimating draw on pre-gamma
// bytes overstates it badly — a mid-grey image reads as 50% of full white
// before gamma and about 22% after — and would throttle the display for no
// reason.
//
// The power scale is then applied to the already-gamma'd bytes, matching
// what WLED and FastLED do. It technically bends the gamma curve slightly,
// but the alternative (scale, re-gamma) costs a second pass over every pixel
// to correct a difference nobody can see.

namespace album {

struct RenderStats {
  float estimateMA = 0;   // draw of the unscaled frame, everything included
  float powerScale = 1;   // what the limiter applied, 0..1
  bool limited = false;   // true when the budget is biting
  int ledCount = 0;
};

class Renderer {
 public:
  /** Adopt settings and a compiled map. `map` must outlive the renderer. */
  void configure(const Settings& s, const XYMap& map);

  /**
   * Render one frame.
   *
   * `image` is width*height*3 packed RGB888 in image order (y down).
   * `wire`  receives ledCount*3 bytes, permuted into channel order and ready
   *         to hand to the driver untouched.
   */
  RenderStats render(const uint8_t* image, uint8_t* wire);

  const PowerConfig& power() const { return power_; }
  float brightness() const { return brightness_; }

 private:
  const XYMap* map_ = nullptr;
  GammaLut gamma_;
  ColorOrder order_;
  PowerConfig power_;
  float brightness_ = 1.0f;
};

}  // namespace album
