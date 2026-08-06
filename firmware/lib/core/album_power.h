#pragma once
#include <cstdint>

// Automatic brightness limiter (ABL), ported from cube-light's cube_power.
// Estimates what a frame would draw and scales it to fit the supply budget.
// Pure math, host-testable — the one part of the firmware where being wrong
// means hot wires rather than an ugly picture.
//
// WHY IDLE DRAW IS MODELLED SEPARATELY
//
// A WS2812B's controller IC draws roughly 1 mA with its LED fully off. That
// is a rounding error on a 10 A supply and the dominant term on a small one:
// 576 panels' worth of LEDs idle at ~576 mA, so an 850 mA budget is already
// two thirds spent before a single pixel lights. Folding idle into the
// per-LED figure would let the limiter believe it can scale that draw away,
// which it cannot — the ICs draw it whatever the pixel values are.

namespace album {

struct PowerConfig {
  /** Total budget in mA for the whole device. 0 disables the limiter.
   *
   *  850 mA is the default because it is the safe ceiling when LED power is
   *  passed through a dev board's 5V pin: the limit there is the board's
   *  VBUS diode and its hair-thin traces, not the upstream supply. Raise
   *  this only once the LEDs are fed from their own 5V rail. */
  float budgetMA = 850.0f;

  /** Draw of one LED at full white (all three channels 255). 55 mA matches
   *  the WLED default for 5V WS281x and the value already configured on the
   *  C3 breadboard. Datasheet worst case is ~60 mA. */
  float perLedFullWhiteMA = 55.0f;

  /** Quiescent draw per LED with the pixel off. */
  float idlePerLedMA = 1.0f;

  /** Fixed overhead: the ESP itself, WiFi averaged, level shifter. Comes off
   *  the top of the budget before any LED gets a share. */
  float controllerMA = 120.0f;
};

struct PowerEstimate {
  float estimateMA;  // what the unscaled frame would draw, everything in
  float scale;       // 0..1 factor to apply so it fits the budget
  bool limited;      // true when scale < 1, i.e. the cap is biting
};

/**
 * Estimate total draw of a frame, in mA.
 *
 * `rgb` must be the FINAL wire values — post-brightness, post-gamma — since
 * that is what the LEDs are actually clocked. Estimating on pre-gamma bytes
 * overstates draw by a wide margin and throttles the display for nothing.
 */
float estimateCurrentMA(const uint8_t* rgb, int numLeds, const PowerConfig& cfg);

/**
 * Scale factor keeping the frame within budget. Returns 1 when it already
 * fits or the limiter is disabled.
 *
 * Only the modulated portion can be scaled: controller and per-LED idle draw
 * are fixed costs. If the budget cannot even cover those, this returns 0 —
 * blanking the display, which is the honest response to a budget that the
 * hardware cannot meet at rest.
 */
PowerEstimate currentLimit(const uint8_t* rgb, int numLeds, const PowerConfig& cfg);

/**
 * Headroom report for the UI: how much of the budget is unavoidable
 * (controller + idle) versus available for light. Lets the settings page
 * explain *why* 850 mA across 576 LEDs looks dim, instead of leaving the
 * user to discover it by squinting.
 */
struct PowerHeadroom {
  float fixedMA;         // controller + all-LED idle
  float availableMA;     // budget - fixed, floored at 0
  float fullWhiteMA;     // what every LED at full white would cost
  float maxWhiteFraction;  // 0..1 of full white the budget can sustain
};
PowerHeadroom headroom(int numLeds, const PowerConfig& cfg);

}  // namespace album
