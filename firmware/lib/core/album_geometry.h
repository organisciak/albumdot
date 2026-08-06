#pragma once
#include <cstdint>

// Matrix geometry: how a chain of 8x8 panels becomes a 24x24 addressable
// image. Pure C++ — the native harness exercises this without hardware,
// which matters because a wrong map is invisible in code review and obvious
// only on the wall.
//
// WHY THIS IS RUNTIME-CONFIGURABLE
//
// Cheap 8x8 WS2812B panels ship in at least three internal layouts, and the
// panel-to-panel chain order is a property of how the thing got soldered,
// not of the design. Hard-coding either means a reflash every time a guess
// is wrong. Instead the map is data: pick the layout from the web UI, run
// the identification patterns (album_testpattern.h), and the LUT rebuilds
// live.
//
// COORDINATES
//
// Image space is x rightward, y DOWNWARD from the top-left — the same
// convention as every image decoder, so derez output drops straight in with
// no vertical flip. Panel grid indices follow the same rule:
//
//     grid index = gy * panelsX + gx        gy = 0 is the TOP row
//
//     0 1 2      <- top row of panels
//     3 4 5
//     6 7 8      <- bottom row
//
// A column wired bottom-up is therefore the chain order {6, 3, 0}.
//
// INDEX SPACE
//
// Outputs are concatenated: output 0 owns [0, len0), output 1 owns
// [len0, len0+len1), and so on — matching WLED's start/length model, so the
// numbers in this firmware's UI mean the same thing as the numbers in the
// WLED config they were transcribed from.

namespace album {

#ifndef ALBUM_PANEL_N
#define ALBUM_PANEL_N 8
#endif
#ifndef ALBUM_PANELS_X
#define ALBUM_PANELS_X 3
#endif
#ifndef ALBUM_PANELS_Y
#define ALBUM_PANELS_Y 3
#endif

constexpr int kPanelN = ALBUM_PANEL_N;          // LEDs per panel side
constexpr int kMaxPanelsX = ALBUM_PANELS_X;
constexpr int kMaxPanelsY = ALBUM_PANELS_Y;
constexpr int kMaxPanels = kMaxPanelsX * kMaxPanelsY;     // 9
constexpr int kPanelLeds = kPanelN * kPanelN;             // 64
constexpr int kMaxLeds = kMaxPanels * kPanelLeds;         // 576
constexpr int kMatrixW = kMaxPanelsX * kPanelN;           // 24
constexpr int kMatrixH = kMaxPanelsY * kPanelN;           // 24
constexpr int kMaxOutputs = 3;

/**
 * How the 64 LEDs inside a single panel are wired. All nine panels are
 * assumed identical, which they are when they came off one reel.
 */
struct PanelLayout {
  bool serpentine = true;  // chain reverses direction every row (or column)
  bool vertical = false;   // chain runs down columns rather than across rows
  bool flipX = false;      // first LED sits on the right edge, not the left
  bool flipY = false;      // first LED sits on the bottom edge, not the top
};

/** One physical data line and the panels strung along it, in chain order. */
struct OutputConfig {
  int8_t gpio = -1;
  uint8_t panelCount = 0;
  uint8_t panels[kMaxPanels] = {0};  // grid indices, first-in-chain first
};

struct PanelMap {
  uint8_t panelsX = kMaxPanelsX;
  uint8_t panelsY = kMaxPanelsY;
  PanelLayout layout;
  uint8_t outputCount = 0;
  OutputConfig outputs[kMaxOutputs];
};

/**
 * The wiring described for the current build: panel columns chained
 * bottom-up, one output per column where channels allow it, otherwise
 * columns daisy-chained onto the last available output.
 *
 * `txChannels` is the number of RMT TX channels the silicon actually has
 * (2 on ESP32-C3, 4 on S3). Asking for more outputs than that does not
 * fail — the driver shares a channel and clocks them out sequentially — so
 * the default map folds the surplus columns into one longer chain instead,
 * which is both faster and what the hardware is soldered as.
 */
PanelMap defaultPanelMap(const int8_t* gpios, int gpioCount, int txChannels);

/**
 * Compiled (x, y) -> LED index lookup. 576 entries of uint16 is 1.2 KB;
 * building it once at boot keeps the render loop free of modulo arithmetic.
 */
class XYMap {
 public:
  /** Compile `map`. Returns false (and leaves the object unusable) if the
   *  configuration is self-inconsistent — duplicate panels, gaps in grid
   *  coverage, out-of-range indices. */
  bool build(const PanelMap& map);

  bool valid() const { return valid_; }
  int width() const { return width_; }
  int height() const { return height_; }
  int ledCount() const { return ledCount_; }
  int outputCount() const { return outputCount_; }
  uint16_t outputStart(int o) const { return outputStart_[o]; }
  uint16_t outputLength(int o) const { return outputLen_[o]; }

  /** LED index for an image pixel. Out-of-range coordinates return 0; call
   *  sites are all bounded loops, so this is a safety net, not a contract. */
  uint16_t index(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return 0;
    return lut_[y * width_ + x];
  }

  /** Reverse lookup: which image pixel does LED `i` light? Used by the
   *  identification patterns and by nothing in the hot path. */
  bool coords(uint16_t i, int& x, int& y) const;

  /** Why build() failed, for surfacing in the web UI. "" when valid. */
  const char* error() const { return error_; }

 private:
  uint16_t lut_[kMaxLeds] = {0};
  uint16_t outputStart_[kMaxOutputs] = {0};
  uint16_t outputLen_[kMaxOutputs] = {0};
  int width_ = 0, height_ = 0, ledCount_ = 0, outputCount_ = 0;
  bool valid_ = false;
  const char* error_ = "not built";
};

/**
 * Index of an LED within its own panel, given panel-local coordinates.
 * Exposed for unit tests — the interesting bugs live here.
 */
int panelLocalIndex(int lx, int ly, const PanelLayout& layout);

}  // namespace album
