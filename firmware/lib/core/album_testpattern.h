#pragma once
#include <cstdint>

#include "album_geometry.h"

// Panel-identification patterns.
//
// These exist because the panel map cannot be reasoned out from a datasheet:
// cheap 8x8 boards ship in several internal layouts and the chain order is a
// property of the soldering. The reliable method is to display something
// whose *correct* appearance is known, look at the wall, and adjust the map
// until they agree. These patterns are chosen so each one isolates a single
// unknown:
//
//   PanelOrder  which panel is first, second, ... in each chain
//   FirstPixel  which corner of each panel holds its LED 0
//   IndexChase  the full within-panel wiring — serpentine vs progressive,
//               row-major vs column-major — read directly off the walk
//   Gradient    end-to-end confirmation once the map is believed correct
//   Corners     orientation: is the image upside down or mirrored
//
// All patterns render into the 24x24 image framebuffer, so they travel
// through exactly the same map, gamma and power path as artwork does. A
// pattern that looked right through a bypass would prove nothing.

namespace album {

enum class TestPattern : uint8_t {
  None = 0,
  PanelOrder,
  FirstPixel,
  IndexChase,
  Gradient,
  Corners,
  SolidWhite,
};

/** Stable id used by the API, e.g. "panel-order". "none" when off. */
const char* testPatternId(TestPattern p);
TestPattern testPatternFromId(const char* id);

struct TestPatternInfo {
  TestPattern pattern;
  const char* id;
  const char* label;
  const char* desc;  // what to look for, not what it draws
};
const TestPatternInfo* testPatterns(int& countOut);

/**
 * Render `pattern` into a width*height RGB888 framebuffer.
 *
 * `frameCounter` advances once per rendered frame and drives the animated
 * patterns; `map` supplies index-space information for the ones that walk
 * the chain rather than the image.
 */
void renderTestPattern(TestPattern pattern, const XYMap& map,
                       uint32_t frameCounter, uint8_t* rgb, int width,
                       int height);

}  // namespace album
