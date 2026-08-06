#include "album_testpattern.h"

#include <cstring>

namespace album {

namespace {

const TestPatternInfo kPatterns[] = {
    {TestPattern::None, "none", "Off", "Show artwork."},
    {TestPattern::PanelOrder, "panel-order", "Panel order",
     "Lights one panel at a time in chain order, cycling once per second. "
     "Note the sequence you see — that is the panel list for each output."},
    {TestPattern::FirstPixel, "first-pixel", "First pixel",
     "Lights LED 0 of every panel. The lit corner is the panel's first "
     "pixel; set flip X / flip Y until it is top-left."},
    {TestPattern::IndexChase, "index-chase", "Index chase",
     "Walks a single dot along the whole chain. If it snakes back and forth "
     "the panels are serpentine; if it jumps back to the same edge each row "
     "they are progressive. A dot moving down instead of across means "
     "vertical."},
    {TestPattern::Gradient, "gradient", "XY gradient",
     "Red rises left to right, green top to bottom. Correct means black "
     "top-left, red top-right, green bottom-left, yellow bottom-right, with "
     "no visible seams between panels."},
    {TestPattern::Corners, "corners", "Corners",
     "Red top-left, green top-right, blue bottom-left, white bottom-right. "
     "The fastest check for a rotated or mirrored image."},
    {TestPattern::SolidWhite, "solid-white", "Solid white",
     "Every pixel full white. Worst-case power draw — watch the limiter "
     "engage, and check for dead or wrong-colour pixels."},
};
constexpr int kPatternCount = sizeof(kPatterns) / sizeof(kPatterns[0]);

inline void setPixel(uint8_t* rgb, int width, int x, int y, uint8_t r, uint8_t g,
                     uint8_t b) {
  uint8_t* p = rgb + (static_cast<size_t>(y) * width + x) * 3;
  p[0] = r;
  p[1] = g;
  p[2] = b;
}

// Six well-separated hues so adjacent panels never read as the same colour.
const uint8_t kPanelColors[][3] = {
    {255, 0, 0},   {0, 255, 0},   {0, 80, 255}, {255, 200, 0},
    {255, 0, 255}, {0, 255, 220},
};
constexpr int kPanelColorCount =
    sizeof(kPanelColors) / sizeof(kPanelColors[0]);

}  // namespace

const char* testPatternId(TestPattern p) {
  for (int i = 0; i < kPatternCount; i++) {
    if (kPatterns[i].pattern == p) return kPatterns[i].id;
  }
  return "none";
}

TestPattern testPatternFromId(const char* id) {
  if (!id) return TestPattern::None;
  for (int i = 0; i < kPatternCount; i++) {
    if (std::strcmp(kPatterns[i].id, id) == 0) return kPatterns[i].pattern;
  }
  return TestPattern::None;
}

const TestPatternInfo* testPatterns(int& countOut) {
  countOut = kPatternCount;
  return kPatterns;
}

void renderTestPattern(TestPattern pattern, const XYMap& map,
                       uint32_t frameCounter, uint8_t* rgb, int width,
                       int height) {
  std::memset(rgb, 0, static_cast<size_t>(width) * height * 3);
  if (pattern == TestPattern::None) return;

  const int panelsX = width / kPanelN;
  const int panelsY = height / kPanelN;
  const int panelCount = panelsX * panelsY;

  switch (pattern) {
    case TestPattern::PanelOrder: {
      // One panel per second at 30 fps, walking the global index space so the
      // order shown is chain order rather than grid order.
      if (!map.valid() || panelCount == 0) return;
      const int step = static_cast<int>((frameCounter / 30) % panelCount);
      const uint16_t base = static_cast<uint16_t>(step * kPanelLeds);
      const uint8_t* c = kPanelColors[step % kPanelColorCount];
      for (int i = 0; i < kPanelLeds; i++) {
        int x, y;
        if (map.coords(static_cast<uint16_t>(base + i), x, y)) {
          setPixel(rgb, width, x, y, c[0], c[1], c[2]);
        }
      }
      break;
    }

    case TestPattern::FirstPixel: {
      if (!map.valid()) return;
      for (int p = 0; p < panelCount; p++) {
        int x, y;
        if (map.coords(static_cast<uint16_t>(p * kPanelLeds), x, y)) {
          const uint8_t* c = kPanelColors[p % kPanelColorCount];
          setPixel(rgb, width, x, y, c[0], c[1], c[2]);
        }
      }
      break;
    }

    case TestPattern::IndexChase: {
      if (!map.valid()) return;
      const int total = map.ledCount();
      if (total <= 0) return;
      // Roughly 12 LEDs/second: slow enough to follow by eye around corners.
      const uint16_t head = static_cast<uint16_t>((frameCounter / 3) % total);
      // A short decaying tail makes the direction of travel unambiguous.
      for (int t = 0; t < 4; t++) {
        const int idx = static_cast<int>(head) - t;
        if (idx < 0) break;
        int x, y;
        if (map.coords(static_cast<uint16_t>(idx), x, y)) {
          const uint8_t v = static_cast<uint8_t>(255 >> (t * 2));
          setPixel(rgb, width, x, y, v, v, v);
        }
      }
      break;
    }

    case TestPattern::Gradient: {
      for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
          const uint8_t r = static_cast<uint8_t>(x * 255 / (width - 1));
          const uint8_t g = static_cast<uint8_t>(y * 255 / (height - 1));
          setPixel(rgb, width, x, y, r, g, 0);
        }
      }
      break;
    }

    case TestPattern::Corners: {
      // 3x3 blocks rather than single pixels: a lone corner pixel is easy to
      // miss behind a diffuser, and a block also shows local orientation.
      const int s = 3;
      for (int dy = 0; dy < s; dy++) {
        for (int dx = 0; dx < s; dx++) {
          setPixel(rgb, width, dx, dy, 255, 0, 0);
          setPixel(rgb, width, width - 1 - dx, dy, 0, 255, 0);
          setPixel(rgb, width, dx, height - 1 - dy, 0, 0, 255);
          setPixel(rgb, width, width - 1 - dx, height - 1 - dy, 255, 255, 255);
        }
      }
      break;
    }

    case TestPattern::SolidWhite:
      std::memset(rgb, 255, static_cast<size_t>(width) * height * 3);
      break;

    default:
      break;
  }
}

}  // namespace album
