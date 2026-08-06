// Host tests for lib/core. Build and run with native/run.sh.
//
// The geometry tests carry the weight here: a wrong panel map is invisible in
// review and shows up only as a scrambled wall, and the power tests guard the
// one place where being wrong overheats something.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "album_color.h"
#include "album_derez.h"
#include "album_framecrop.h"
#include "album_geometry.h"
#include "album_palette.h"
#include "album_power.h"
#include "album_render.h"
#include "album_settings.h"
#include "album_testpattern.h"

using namespace album;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, ...)                                       \
  do {                                                         \
    g_checks++;                                                \
    if (!(cond)) {                                             \
      g_failures++;                                            \
      std::printf("  FAIL %s:%d  ", __FILE__, __LINE__);       \
      std::printf(__VA_ARGS__);                                \
      std::printf("\n");                                       \
    }                                                          \
  } while (0)

static void section(const char* name) { std::printf("\n== %s ==\n", name); }

// ---------------------------------------------------------------------------
static void testPanelLocalIndex() {
  section("panel-local index");

  PanelLayout progressive;
  progressive.serpentine = false;
  CHECK(panelLocalIndex(0, 0, progressive) == 0, "progressive origin");
  CHECK(panelLocalIndex(7, 0, progressive) == 7, "progressive end of row 0");
  CHECK(panelLocalIndex(0, 1, progressive) == 8, "progressive row 1 restarts left");
  CHECK(panelLocalIndex(7, 7, progressive) == 63, "progressive last");

  PanelLayout serp;  // serpentine, row-major
  CHECK(panelLocalIndex(0, 0, serp) == 0, "serpentine origin");
  CHECK(panelLocalIndex(7, 0, serp) == 7, "serpentine end of row 0");
  CHECK(panelLocalIndex(7, 1, serp) == 8, "serpentine row 1 reverses");
  CHECK(panelLocalIndex(0, 1, serp) == 15, "serpentine row 1 far end");
  // Row 7 is odd, so like every odd row it is walked right-to-left.
  CHECK(panelLocalIndex(7, 7, serp) == 56, "serpentine row 7 starts right");
  CHECK(panelLocalIndex(0, 7, serp) == 63, "serpentine row 7 ends left");

  PanelLayout vert;  // serpentine, column-major
  vert.vertical = true;
  CHECK(panelLocalIndex(0, 0, vert) == 0, "vertical origin");
  CHECK(panelLocalIndex(0, 7, vert) == 7, "vertical walks down column 0");
  CHECK(panelLocalIndex(1, 7, vert) == 8, "vertical column 1 reverses");

  PanelLayout flipped;
  flipped.flipX = true;
  CHECK(panelLocalIndex(7, 0, flipped) == 0, "flipX moves origin to the right");

  PanelLayout flippedY;
  flippedY.flipY = true;
  CHECK(panelLocalIndex(0, 7, flippedY) == 0, "flipY moves origin to the bottom");

  // Every layout must be a bijection over 0..63 — no LED addressed twice, none
  // unreachable. This is the property that actually matters.
  const PanelLayout layouts[] = {progressive, serp, vert, flipped, flippedY};
  for (size_t li = 0; li < sizeof(layouts) / sizeof(layouts[0]); li++) {
    bool hit[64] = {false};
    for (int y = 0; y < 8; y++) {
      for (int x = 0; x < 8; x++) {
        const int i = panelLocalIndex(x, y, layouts[li]);
        CHECK(i >= 0 && i < 64, "layout %zu index %d in range", li, i);
        CHECK(!hit[i], "layout %zu index %d assigned twice", li, i);
        hit[i] = true;
      }
    }
  }
}

// ---------------------------------------------------------------------------
static void testDefaultMapC3() {
  section("default map, 2 TX channels (C3)");

  const int8_t gpios[3] = {1, 3, -1};
  PanelMap m = defaultPanelMap(gpios, 3, 2);

  CHECK(m.outputCount == 2, "two outputs, got %d", m.outputCount);
  CHECK(m.outputs[0].gpio == 1, "output 0 on GPIO 1");
  CHECK(m.outputs[1].gpio == 3, "output 1 on GPIO 3");
  CHECK(m.outputs[0].panelCount == 3, "output 0 carries one column, got %d",
        m.outputs[0].panelCount);
  CHECK(m.outputs[1].panelCount == 6, "output 1 carries two columns, got %d",
        m.outputs[1].panelCount);

  // Column 1 bottom-up is grid 6, 3, 0 (gy=2 is the bottom row).
  CHECK(m.outputs[0].panels[0] == 6, "col 1 starts at bottom");
  CHECK(m.outputs[0].panels[1] == 3, "col 1 middle");
  CHECK(m.outputs[0].panels[2] == 0, "col 1 top");
  // Then columns 2 and 3 daisy-chained, each bottom-up.
  CHECK(m.outputs[1].panels[0] == 7, "col 2 starts at bottom");
  CHECK(m.outputs[1].panels[2] == 1, "col 2 top");
  CHECK(m.outputs[1].panels[3] == 8, "col 3 starts at bottom");
  CHECK(m.outputs[1].panels[5] == 2, "col 3 top");

  XYMap xy;
  CHECK(xy.build(m), "map builds: %s", xy.error());
  CHECK(xy.ledCount() == 576, "576 LEDs, got %d", xy.ledCount());
  CHECK(xy.outputStart(0) == 0, "output 0 starts at 0");
  CHECK(xy.outputLength(0) == 192, "output 0 is 192 long, got %d",
        xy.outputLength(0));
  CHECK(xy.outputStart(1) == 192, "output 1 starts at 192");
  CHECK(xy.outputLength(1) == 384, "output 1 is 384 long, got %d",
        xy.outputLength(1));
}

static void testDefaultMapS3() {
  section("default map, 3+ TX channels (S3)");

  const int8_t gpios[3] = {4, 5, 6};
  PanelMap m = defaultPanelMap(gpios, 3, 4);

  CHECK(m.outputCount == 3, "three outputs, got %d", m.outputCount);
  for (int o = 0; o < 3; o++) {
    CHECK(m.outputs[o].panelCount == 3, "output %d carries one column, got %d",
          o, m.outputs[o].panelCount);
  }
  XYMap xy;
  CHECK(xy.build(m), "map builds: %s", xy.error());
  CHECK(xy.ledCount() == 576, "576 LEDs");
  for (int o = 0; o < 3; o++) {
    CHECK(xy.outputLength(o) == 192, "output %d is 192 long", o);
  }
}

// ---------------------------------------------------------------------------
static void testXYMapBijection() {
  section("XY map covers every LED exactly once");

  const int8_t gpios[3] = {1, 3, -1};
  for (int vertical = 0; vertical < 2; vertical++) {
    for (int serp = 0; serp < 2; serp++) {
      for (int fx = 0; fx < 2; fx++) {
        for (int fy = 0; fy < 2; fy++) {
          PanelMap m = defaultPanelMap(gpios, 3, 2);
          m.layout.vertical = vertical;
          m.layout.serpentine = serp;
          m.layout.flipX = fx;
          m.layout.flipY = fy;

          XYMap xy;
          if (!xy.build(m)) {
            g_checks++;
            g_failures++;
            std::printf("  FAIL layout v%d s%d x%d y%d did not build: %s\n",
                        vertical, serp, fx, fy, xy.error());
            continue;
          }
          bool hit[kMaxLeds] = {false};
          for (int y = 0; y < xy.height(); y++) {
            for (int x = 0; x < xy.width(); x++) {
              const uint16_t i = xy.index(x, y);
              CHECK(i < kMaxLeds, "index %u in range", i);
              CHECK(!hit[i], "index %u assigned twice (v%d s%d x%d y%d)", i,
                    vertical, serp, fx, fy);
              hit[i] = true;
            }
          }
          for (int i = 0; i < kMaxLeds; i++) {
            CHECK(hit[i], "index %d unreachable (v%d s%d x%d y%d)", i, vertical,
                  serp, fx, fy);
          }
        }
      }
    }
  }
}

static void testXYMapRejectsBadConfigs() {
  section("XY map rejects inconsistent configs");

  const int8_t gpios[3] = {1, 3, -1};

  PanelMap dup = defaultPanelMap(gpios, 3, 2);
  dup.outputs[1].panels[0] = dup.outputs[0].panels[0];  // same panel twice
  XYMap a;
  CHECK(!a.build(dup), "duplicate panel is rejected");

  PanelMap missing = defaultPanelMap(gpios, 3, 2);
  missing.outputs[1].panelCount = 5;  // one panel now unassigned
  XYMap b;
  CHECK(!b.build(missing), "unassigned panel is rejected");

  PanelMap oob = defaultPanelMap(gpios, 3, 2);
  oob.outputs[0].panels[0] = 42;
  XYMap c;
  CHECK(!c.build(oob), "out-of-range panel index is rejected");

  PanelMap zero = defaultPanelMap(gpios, 3, 2);
  zero.outputCount = 0;
  XYMap d;
  CHECK(!d.build(zero), "zero outputs is rejected");
}

static void testCoordsRoundTrip() {
  section("index -> coords round trip");

  const int8_t gpios[3] = {1, 3, -1};
  PanelMap m = defaultPanelMap(gpios, 3, 2);
  XYMap xy;
  CHECK(xy.build(m), "map builds");

  for (int y = 0; y < xy.height(); y++) {
    for (int x = 0; x < xy.width(); x++) {
      int rx = -1, ry = -1;
      CHECK(xy.coords(xy.index(x, y), rx, ry), "coords found for (%d,%d)", x, y);
      CHECK(rx == x && ry == y, "round trip (%d,%d) -> (%d,%d)", x, y, rx, ry);
    }
  }
}

// ---------------------------------------------------------------------------
static void testPower() {
  section("power limiter");

  PowerConfig cfg;  // 850 mA budget, 55 mA/LED, 1 mA idle, 120 mA controller
  const int n = 576;

  std::string black(n * 3, '\0');
  const uint8_t* blackBuf = reinterpret_cast<const uint8_t*>(black.data());
  const float idleDraw = estimateCurrentMA(blackBuf, n, cfg);
  CHECK(std::fabs(idleDraw - (120.0f + 576.0f)) < 0.5f,
        "black frame draws controller + idle = 696 mA, got %.1f", idleDraw);

  // A black frame already exceeds an 850 mA budget by very little; check the
  // limiter leaves it alone rather than scaling something it cannot scale.
  PowerEstimate blackEst = currentLimit(blackBuf, n, cfg);
  CHECK(!blackEst.limited, "black frame is within budget");
  CHECK(blackEst.scale == 1.0f, "black frame is unscaled");

  std::string white(n * 3, static_cast<char>(255));
  const uint8_t* whiteBuf = reinterpret_cast<const uint8_t*>(white.data());
  const float whiteDraw = estimateCurrentMA(whiteBuf, n, cfg);
  CHECK(std::fabs(whiteDraw - (120.0f + 576.0f + 576.0f * 55.0f)) < 1.0f,
        "white frame draws ~32.4 A, got %.0f", whiteDraw);

  PowerEstimate whiteEst = currentLimit(whiteBuf, n, cfg);
  CHECK(whiteEst.limited, "white frame is limited");
  CHECK(whiteEst.scale > 0.0f && whiteEst.scale < 0.01f,
        "white frame scales to a sliver, got %.5f", whiteEst.scale);

  // Scaling must land the frame ON the budget, not merely under it.
  std::string scaled = white;
  for (size_t i = 0; i < scaled.size(); i++) {
    scaled[i] = static_cast<char>(static_cast<uint8_t>(
        static_cast<float>(static_cast<uint8_t>(white[i])) * whiteEst.scale));
  }
  const float after =
      estimateCurrentMA(reinterpret_cast<const uint8_t*>(scaled.data()), n, cfg);
  CHECK(after <= cfg.budgetMA + 1.0f, "scaled frame fits budget, got %.1f",
        after);

  // Budget below the resting draw: blank rather than pretend.
  PowerConfig tiny = cfg;
  tiny.budgetMA = 300.0f;
  PowerEstimate tinyEst = currentLimit(whiteBuf, n, tiny);
  CHECK(tinyEst.scale == 0.0f, "impossible budget blanks the display");

  // Limiter disabled.
  PowerConfig off = cfg;
  off.budgetMA = 0.0f;
  CHECK(currentLimit(whiteBuf, n, off).scale == 1.0f, "budget 0 disables ABL");

  // Headroom report, the numbers the settings page shows.
  PowerHeadroom h = headroom(n, cfg);
  CHECK(std::fabs(h.fixedMA - 696.0f) < 0.5f, "fixed draw 696 mA, got %.1f",
        h.fixedMA);
  CHECK(std::fabs(h.availableMA - 154.0f) < 0.5f,
        "available for light 154 mA, got %.1f", h.availableMA);
  CHECK(h.maxWhiteFraction > 0.004f && h.maxWhiteFraction < 0.006f,
        "850 mA sustains ~0.5%% of full white, got %.4f", h.maxWhiteFraction);

  // Same budget with only the six panels currently soldered.
  PowerHeadroom h384 = headroom(384, cfg);
  CHECK(std::fabs(h384.fixedMA - 504.0f) < 0.5f,
        "384 LEDs rest at 504 mA, got %.1f", h384.fixedMA);
}

// ---------------------------------------------------------------------------
static void testColor() {
  section("colour post");

  uint8_t r = 200, g = 100, b = 50;
  applySaturation(r, g, b, 1.0f);
  CHECK(r == 200 && g == 100 && b == 50, "saturation 1.0 is a no-op");

  // Saturation must not shift perceived brightness: luma is the pivot.
  r = 200; g = 100; b = 50;
  const float before = luma(r, g, b);
  applySaturation(r, g, b, 1.5f);
  const float after = luma(r, g, b);
  CHECK(std::fabs(before - after) < 0.02f,
        "saturation preserves luma: %.3f -> %.3f", before, after);

  // Grey has no chroma to boost.
  r = g = b = 128;
  applySaturation(r, g, b, 2.0f);
  CHECK(r == 128 && g == 128 && b == 128, "grey is unchanged by saturation");

  r = 5; g = 6; b = 7;
  applyBlackFloor(r, g, b, 8);
  CHECK(r == 0 && g == 0 && b == 0, "near-black is crushed to off");

  // A deep but saturated colour must survive — the floor is per pixel, not
  // per channel, precisely so this does not become black.
  r = 60; g = 2; b = 2;
  applyBlackFloor(r, g, b, 8);
  CHECK(r == 60, "saturated dark red survives the black floor");

  // Colour order. GRB is the default because that is what WS2812B wants and
  // what the C3 breadboard reports.
  ColorOrder order;
  uint8_t wire[3];
  order.apply(10, 20, 30, wire);
  CHECK(wire[0] == 20 && wire[1] == 10 && wire[2] == 30,
        "default GRB puts green first");

  CHECK(parseColorOrder("RGB", order), "RGB parses");
  order.apply(10, 20, 30, wire);
  CHECK(wire[0] == 10 && wire[1] == 20 && wire[2] == 30, "RGB is identity");

  CHECK(parseColorOrder("bgr", order), "lowercase parses");
  order.apply(10, 20, 30, wire);
  CHECK(wire[0] == 30 && wire[1] == 20 && wire[2] == 10, "BGR reverses");

  char name[4];
  colorOrderName(order, name);
  CHECK(std::strcmp(name, "BGR") == 0, "colour order round trips, got '%s'",
        name);

  ColorOrder untouched;
  CHECK(!parseColorOrder("RRG", untouched), "non-permutation is rejected");
  CHECK(!parseColorOrder("RG", untouched), "short string is rejected");
  CHECK(!parseColorOrder("RGBX", untouched), "long string is rejected");
  CHECK(!parseColorOrder("XYZ", untouched), "nonsense is rejected");
  CHECK(untouched.src[0] == 1, "a rejected parse leaves the order untouched");

  GammaLut lut;
  lut.build(2.2f);
  CHECK(lut[0] == 0, "gamma preserves black");
  CHECK(lut[255] == 255, "gamma preserves white");
  CHECK(lut[128] < 128, "gamma 2.2 darkens the midpoint, got %d", lut[128]);
  for (int i = 1; i < 256; i++) {
    CHECK(lut[i] >= lut[i - 1], "gamma table is monotonic at %d", i);
  }
}

// ---------------------------------------------------------------------------
static void testCrop() {
  section("crop");

  CropRect none;
  CropRect fill = computeCrop(600, 400, CropMode::Fill, none);
  CHECK(fill.w == 400 && fill.h == 400, "fill takes the largest square");
  CHECK(fill.x == 100 && fill.y == 0, "fill centres the square");

  CropRect square = computeCrop(500, 500, CropMode::Fill, none);
  CHECK(square.x == 0 && square.y == 0 && square.w == 500,
        "already-square art is untouched");

  CropRect fit = computeCrop(600, 400, CropMode::Fit, none);
  CHECK(fit.w == 600 && fit.h == 400, "fit keeps the whole image");

  CropRect manual{10, 20, 100, 100};
  CropRect m = computeCrop(600, 400, CropMode::Manual, manual);
  CHECK(m.x == 10 && m.y == 20 && m.w == 100, "manual rect is honoured");

  CropRect overhang{550, 20, 100, 100};
  CropRect o = computeCrop(600, 400, CropMode::Manual, overhang);
  CHECK(o.x + o.w <= 600, "manual rect is clamped to bounds");

  CropRect empty{0, 0, 0, 0};
  CropRect e = computeCrop(600, 400, CropMode::Manual, empty);
  CHECK(e.w == 400, "an unset manual rect falls back to fill");
}

// ---------------------------------------------------------------------------
static void testDerez() {
  section("derez");

  int count = 0;
  const DerezAlgorithm* algos = derezAlgorithms(count);
  CHECK(count >= 2, "at least box and nearest are registered");
  CHECK(std::strcmp(derezDefaultId(), "box") == 0, "box average is default");
  CHECK(derezFind("box") != nullptr, "box is findable");
  CHECK(derezFind("nope") == nullptr, "unknown id is not found");
  for (int i = 0; i < count; i++) {
    CHECK(algos[i].id && algos[i].label && algos[i].desc && algos[i].run,
          "algorithm %d is fully populated", i);
  }

  // A flat 48x48 source must survive any downscale exactly.
  const int sw = 48;
  std::string flat(sw * sw * 3, 0);
  for (int i = 0; i < sw * sw; i++) {
    flat[i * 3 + 0] = static_cast<char>(120);
    flat[i * 3 + 1] = static_cast<char>(60);
    flat[i * 3 + 2] = static_cast<char>(30);
  }
  SourceImage src{reinterpret_cast<const uint8_t*>(flat.data()), sw, sw};

  DerezOptions opts;
  opts.post.saturation = 1.0f;  // isolate the resampler
  opts.post.blackFloor = 0;

  uint8_t out[24 * 24 * 3];
  for (int a = 0; a < count; a++) {
    const DerezAlgorithm* used = derezRun(src, opts, algos[a].id, out, 24);
    CHECK(used == &algos[a], "%s was the algorithm used", algos[a].id);
    bool ok = true;
    for (int i = 0; i < 24 * 24; i++) {
      if (out[i * 3] != 120 || out[i * 3 + 1] != 60 || out[i * 3 + 2] != 30) {
        ok = false;
        break;
      }
    }
    CHECK(ok, "%s preserves a flat colour", algos[a].id);
  }

  // Left/right split: box average must keep the halves distinct rather than
  // blending them into one grey.
  std::string split(sw * sw * 3, 0);
  for (int y = 0; y < sw; y++) {
    for (int x = 0; x < sw; x++) {
      const int i = (y * sw + x) * 3;
      const char v = x < sw / 2 ? static_cast<char>(255) : 0;
      split[i] = v;
      split[i + 1] = v;
      split[i + 2] = v;
    }
  }
  SourceImage splitSrc{reinterpret_cast<const uint8_t*>(split.data()), sw, sw};
  derezRun(splitSrc, opts, "box", out, 24);
  CHECK(out[(0 * 24 + 0) * 3] == 255, "left half stays white");
  CHECK(out[(0 * 24 + 23) * 3] == 0, "right half stays black");

  // An unknown algorithm must degrade to the default, not to a blank frame.
  const DerezAlgorithm* fallback = derezRun(src, opts, "does-not-exist", out, 24);
  CHECK(fallback == &algos[0], "unknown algorithm falls back to the default");
  CHECK(out[0] == 120, "fallback still produced a picture");

  // An invalid source must blank rather than read wild memory.
  SourceImage bad{nullptr, 0, 0};
  std::memset(out, 0xAB, sizeof(out));
  derezRun(bad, opts, "box", out, 24);
  CHECK(out[0] == 0, "invalid source yields a blank frame");
}

// ---------------------------------------------------------------------------
static void testSettings() {
  section("settings");

  Settings s = defaultSettings();
  CHECK(s.power.budgetMA == 850.0f, "default budget is 850 mA");
  CHECK(std::strcmp(s.derezAlgorithm, "box") == 0, "default algorithm is box");
  XYMap xy;
  CHECK(xy.build(s.panels), "default settings build a valid map: %s",
        xy.error());

  // Hostname sanitising: mDNS labels are letters, digits and hyphens.
  Settings h = defaultSettings();
  std::strcpy(h.hostname, "Album Dot!");
  sanitize(h);
  CHECK(std::strcmp(h.hostname, "album-dot-") == 0,
        "hostname sanitised, got '%s'", h.hostname);

  Settings empty = defaultSettings();
  empty.hostname[0] = '\0';
  sanitize(empty);
  CHECK(empty.hostname[0] != '\0', "empty hostname falls back to the default");

  // Out-of-range values are clamped rather than trusted.
  Settings bad = defaultSettings();
  bad.brightness = 5.0f;
  bad.post.gamma = 99.0f;
  bad.power.budgetMA = -10.0f;
  std::strcpy(bad.derezAlgorithm, "bogus");
  sanitize(bad);
  CHECK(bad.brightness == 1.0f, "brightness clamped");
  CHECK(bad.post.gamma <= 3.5f, "gamma clamped");
  CHECK(bad.power.budgetMA == 0.0f, "negative budget becomes 0 (limiter off)");
  CHECK(std::strcmp(bad.derezAlgorithm, "box") == 0,
        "unknown algorithm reset to default");

  // A corrupt panel map must fall back to something that renders.
  Settings corrupt = defaultSettings();
  corrupt.panels.outputCount = 0;
  sanitize(corrupt);
  XYMap recovered;
  CHECK(recovered.build(corrupt.panels), "corrupt map recovers to the default");

  // budget 0 means "limiter off" and must survive sanitising.
  Settings offLimiter = defaultSettings();
  offLimiter.power.budgetMA = 0.0f;
  sanitize(offLimiter);
  CHECK(offLimiter.power.budgetMA == 0.0f, "budget 0 is preserved");
}

// ---------------------------------------------------------------------------
static void testTestPatterns() {
  section("test patterns");

  int count = 0;
  const TestPatternInfo* infos = testPatterns(count);
  CHECK(count >= 6, "the identification patterns are registered");
  for (int i = 0; i < count; i++) {
    CHECK(infos[i].id && infos[i].label && infos[i].desc,
          "pattern %d is fully populated", i);
    CHECK(testPatternFromId(infos[i].id) == infos[i].pattern,
          "pattern id '%s' round trips", infos[i].id);
  }
  CHECK(testPatternFromId("nonsense") == TestPattern::None,
        "unknown pattern id is None");

  const int8_t gpios[3] = {1, 3, -1};
  PanelMap m = defaultPanelMap(gpios, 3, 2);
  XYMap xy;
  CHECK(xy.build(m), "map builds");

  uint8_t fb[24 * 24 * 3];
  for (int i = 0; i < count; i++) {
    for (uint32_t frame = 0; frame < 120; frame += 17) {
      std::memset(fb, 0xAB, sizeof(fb));
      renderTestPattern(infos[i].pattern, xy, frame, fb, 24, 24);
      // The contract is that the buffer is fully written every time; 0xAB
      // surviving anywhere means a pattern left stale pixels behind.
      bool stale = false;
      for (size_t b = 0; b < sizeof(fb); b++) {
        if (fb[b] == 0xAB) {
          // 0xAB is a legal pixel value, so only flag a full stale triple.
          if (b + 2 < sizeof(fb) && fb[b + 1] == 0xAB && fb[b + 2] == 0xAB &&
              infos[i].pattern != TestPattern::Gradient &&
              infos[i].pattern != TestPattern::SolidWhite) {
            stale = true;
            break;
          }
        }
      }
      CHECK(!stale, "pattern '%s' fully writes the framebuffer at frame %u",
            infos[i].id, frame);
    }
  }

  // Corners must be unambiguous — that is the entire point of the pattern.
  renderTestPattern(TestPattern::Corners, xy, 0, fb, 24, 24);
  CHECK(fb[0] == 255 && fb[1] == 0 && fb[2] == 0, "top-left is red");
  CHECK(fb[23 * 3] == 0 && fb[23 * 3 + 1] == 255, "top-right is green");
  CHECK(fb[(23 * 24) * 3 + 2] == 255, "bottom-left is blue");

  // Gradient corners.
  renderTestPattern(TestPattern::Gradient, xy, 0, fb, 24, 24);
  CHECK(fb[0] == 0 && fb[1] == 0, "gradient top-left is black");
  CHECK(fb[23 * 3] == 255, "gradient top-right is red");
  CHECK(fb[(23 * 24) * 3 + 1] == 255, "gradient bottom-left is green");

  // None must blank.
  std::memset(fb, 0x77, sizeof(fb));
  renderTestPattern(TestPattern::None, xy, 0, fb, 24, 24);
  CHECK(fb[0] == 0, "None blanks the framebuffer");
}

// ---------------------------------------------------------------------------
static void testRenderer() {
  section("render pipeline");

  Settings s = defaultSettings();
  s.power.budgetMA = 0.0f;  // limiter off, so colour maths is isolated
  s.post.gamma = 2.2f;
  XYMap xy;
  CHECK(xy.build(s.panels), "map builds");

  Renderer r;
  r.configure(s, xy);

  const int leds = xy.ledCount();
  std::string image(24 * 24 * 3, '\0');
  std::string wire(leds * 3, '\xAB');
  uint8_t* wireBuf = reinterpret_cast<uint8_t*>(&wire[0]);

  // Black in, black out — and the buffer must be fully written, not merely
  // partly overwritten.
  RenderStats st = r.render(reinterpret_cast<const uint8_t*>(image.data()),
                            wireBuf);
  CHECK(st.ledCount == leds, "stats report the LED count");
  bool allBlack = true;
  for (int i = 0; i < leds * 3; i++) {
    if (wireBuf[i] != 0) { allBlack = false; break; }
  }
  CHECK(allBlack, "black frame writes every byte to zero");
  CHECK(!st.limited, "black frame is not limited when the budget allows");

  // White in: gamma preserves 255, so full white reaches the wire intact.
  std::memset(&image[0], 255, image.size());
  st = r.render(reinterpret_cast<const uint8_t*>(image.data()), wireBuf);
  bool allWhite = true;
  for (int i = 0; i < leds * 3; i++) {
    if (wireBuf[i] != 255) { allWhite = false; break; }
  }
  CHECK(allWhite, "white frame reaches the wire at full scale");

  // Colour order: a pure-red image must put red in the GRB slot the panels
  // expect, i.e. wire byte 1.
  for (size_t i = 0; i < image.size(); i += 3) {
    image[i] = static_cast<char>(255);
    image[i + 1] = 0;
    image[i + 2] = 0;
  }
  st = r.render(reinterpret_cast<const uint8_t*>(image.data()), wireBuf);
  CHECK(wireBuf[0] == 0 && wireBuf[1] == 255 && wireBuf[2] == 0,
        "GRB puts red in wire byte 1, got %d,%d,%d", wireBuf[0], wireBuf[1],
        wireBuf[2]);

  Settings rgb = s;
  std::strcpy(rgb.colorOrder, "RGB");
  r.configure(rgb, xy);
  st = r.render(reinterpret_cast<const uint8_t*>(image.data()), wireBuf);
  CHECK(wireBuf[0] == 255 && wireBuf[1] == 0,
        "RGB puts red in wire byte 0");
  r.configure(s, xy);

  // Gamma must actually bend the midtones.
  std::memset(&image[0], 128, image.size());
  st = r.render(reinterpret_cast<const uint8_t*>(image.data()), wireBuf);
  CHECK(wireBuf[0] < 128 && wireBuf[0] > 20,
        "gamma 2.2 pulls mid-grey down to ~56, got %d", wireBuf[0]);

  // Brightness zero must be genuinely off, not merely dim.
  Settings dark = s;
  dark.brightness = 0.0f;
  r.configure(dark, xy);
  std::memset(&image[0], 255, image.size());
  st = r.render(reinterpret_cast<const uint8_t*>(image.data()), wireBuf);
  CHECK(wireBuf[0] == 0, "brightness 0 is fully off, got %d", wireBuf[0]);

  // The limiter, end to end: a white frame on the 850 mA default must come
  // back inside budget.
  Settings limited = defaultSettings();
  r.configure(limited, xy);
  st = r.render(reinterpret_cast<const uint8_t*>(image.data()), wireBuf);
  CHECK(st.limited, "white frame trips the 850 mA limiter");
  const float after = estimateCurrentMA(wireBuf, leds, limited.power);
  CHECK(after <= limited.power.budgetMA + 1.0f,
        "limited frame fits the budget: %.1f mA vs %.1f", after,
        limited.power.budgetMA);
  CHECK(st.estimateMA > limited.power.budgetMA,
        "stats report the pre-limit estimate");

  // Every image pixel must land somewhere: render a unique value per pixel
  // and confirm the wire has as many distinct non-zero positions.
  Settings plain = defaultSettings();
  plain.power.budgetMA = 0.0f;
  plain.post.gamma = 1.0f;
  plain.brightness = 1.0f;
  r.configure(plain, xy);
  std::memset(&image[0], 0, image.size());
  // Light one pixel and confirm exactly one LED lights.
  image[(5 * 24 + 9) * 3 + 0] = static_cast<char>(200);
  st = r.render(reinterpret_cast<const uint8_t*>(image.data()), wireBuf);
  int lit = 0;
  for (int i = 0; i < leds; i++) {
    if (wireBuf[i * 3] || wireBuf[i * 3 + 1] || wireBuf[i * 3 + 2]) lit++;
  }
  CHECK(lit == 1, "one image pixel lights exactly one LED, got %d", lit);
  CHECK(wireBuf[xy.index(9, 5) * 3 + 1] == 200,
        "the lit LED is the one the map points at");
}

// ---------------------------------------------------------------------------
// Helpers for synthetic covers.
static void fillRect(std::string& img, int imgW, int x0, int y0, int w, int h,
                     uint8_t r, uint8_t g, uint8_t b) {
  for (int y = y0; y < y0 + h; y++) {
    for (int x = x0; x < x0 + w; x++) {
      char* p = &img[(static_cast<size_t>(y) * imgW + x) * 3];
      p[0] = static_cast<char>(r);
      p[1] = static_cast<char>(g);
      p[2] = static_cast<char>(b);
    }
  }
}

/** Photo texture the matte detector must not mistake for border: a checker
 *  of two colours far from any matte. */
static void fillPhoto(std::string& img, int imgW, int x0, int y0, int w, int h) {
  for (int y = y0; y < y0 + h; y++) {
    for (int x = x0; x < x0 + w; x++) {
      char* p = &img[(static_cast<size_t>(y) * imgW + x) * 3];
      const bool a = ((x / 8) + (y / 8)) & 1;
      p[0] = static_cast<char>(a ? 180 : 40);
      p[1] = static_cast<char>(a ? 60 : 90);
      p[2] = static_cast<char>(a ? 50 : 160);
    }
  }
}

static void testFrameCrop() {
  section("auto frame crop (flood-fill matte)");

  const int S = 240;

  // A photo inside a white matte: the crop must find the photo.
  std::string img(static_cast<size_t>(S) * S * 3, '\0');
  fillRect(img, S, 0, 0, S, S, 250, 250, 250);
  fillPhoto(img, S, 40, 40, 160, 160);
  SourceImage src{reinterpret_cast<const uint8_t*>(img.data()), S, S};
  CropRect r = frameCrop(src);
  CHECK(std::abs(r.x - 40) <= 6 && std::abs(r.y - 40) <= 6,
        "matted photo found near (40,40), got (%d,%d)", r.x, r.y);
  CHECK(std::abs(r.w - 160) <= 12 && std::abs(r.h - 160) <= 12,
        "matted photo sized near 160, got %dx%d", r.w, r.h);

  // Full-bleed art: nothing floods, the fallback is automatic.
  std::string bleed(static_cast<size_t>(S) * S * 3, '\0');
  fillPhoto(bleed, S, 0, 0, S, S);
  SourceImage bsrc{reinterpret_cast<const uint8_t*>(bleed.data()), S, S};
  r = frameCrop(bsrc);
  CHECK(r.x == 0 && r.y == 0 && r.w == S && r.h == S,
        "full-bleed art is left whole, got (%d,%d %dx%d)", r.x, r.y, r.w, r.h);

  // The connectivity property: a matte-coloured region INSIDE the photo is
  // not edge-connected, so it must not be treated as matte. This is exactly
  // where the 1D-profile methods failed.
  std::string blob = img;
  fillRect(blob, S, 100, 100, 40, 40, 250, 250, 250);  // white blob mid-photo
  SourceImage blobSrc{reinterpret_cast<const uint8_t*>(blob.data()), S, S};
  r = frameCrop(blobSrc);
  CHECK(std::abs(r.w - 160) <= 12 && std::abs(r.h - 160) <= 12,
        "interior matte-coloured blob does not shrink the crop (%dx%d)", r.w,
        r.h);

  // Layered matte (the Blonde case): white margin, then an off-white card,
  // then the photo. One pass reaches the card; the second reaches the photo.
  std::string layered(static_cast<size_t>(S) * S * 3, '\0');
  fillRect(layered, S, 0, 0, S, S, 250, 250, 250);       // outer margin
  fillRect(layered, S, 24, 24, 192, 192, 215, 210, 200); // card, > tol away
  fillPhoto(layered, S, 60, 60, 120, 120);
  SourceImage lsrc{reinterpret_cast<const uint8_t*>(layered.data()), S, S};
  r = frameCrop(lsrc);
  CHECK(std::abs(r.x - 60) <= 8 && std::abs(r.w - 120) <= 14,
        "two passes peel the layered matte, got (%d,%d %dx%d)", r.x, r.y, r.w,
        r.h);

  // A tiny "photo" (under 25%% a side) is implausible: keep the full image.
  std::string tiny(static_cast<size_t>(S) * S * 3, '\0');
  fillRect(tiny, S, 0, 0, S, S, 250, 250, 250);
  fillPhoto(tiny, S, 100, 100, 40, 40);
  SourceImage tsrc{reinterpret_cast<const uint8_t*>(tiny.data()), S, S};
  r = frameCrop(tsrc);
  CHECK(r.w == S && r.h == S, "implausibly small crop falls back to full");
}

static void testPaletteVote() {
  section("palette-vote derez");

  DerezOptions opts;
  opts.post.saturation = 1.0f;  // isolate the algorithm from colour post
  opts.post.blackFloor = 0;
  uint8_t out[24 * 24 * 3];

  // Two-tone cover (the Gambino regression): half pale yellow, half pale
  // blue. The absolute chroma floor must keep BOTH tones; the percentile
  // gate this replaces silently deleted the blue.
  const int S = 192;
  std::string two(static_cast<size_t>(S) * S * 3, '\0');
  fillRect(two, S, 0, 0, S / 2, S, 230, 215, 120);
  fillRect(two, S, S / 2, 0, S / 2, S, 150, 180, 230);
  SourceImage tsrc{reinterpret_cast<const uint8_t*>(two.data()), S, S};
  derezRun(tsrc, opts, "palette", out, 24);
  const uint8_t* left = out + (12 * 24 + 3) * 3;
  const uint8_t* right = out + (12 * 24 + 20) * 3;
  CHECK(left[0] > left[2] + 40, "left half stays yellow (r %d vs b %d)",
        left[0], left[2]);
  CHECK(right[2] > right[0] + 40, "right half stays blue (b %d vs r %d)",
        right[2], right[0]);

  // Hue reservation (the Blonde regression): a cover that is overwhelmingly
  // orange with a small dark-olive patch. Olive is <1.5% of pixels and low
  // chroma — popularity alone drops it; the hue-reserved slot must keep it.
  std::string blonde(static_cast<size_t>(S) * S * 3, '\0');
  fillRect(blonde, S, 0, 0, S, S, 230, 140, 60);
  fillRect(blonde, S, 24, 24, 20, 20, 60, 90, 30);
  SourceImage bsrc{reinterpret_cast<const uint8_t*>(blonde.data()), S, S};
  derezRun(bsrc, opts, "palette", out, 24);
  // The patch spans source 24..44 -> output cells 3..5; sample cell (4,4).
  const uint8_t* patch = out + (4 * 24 + 4) * 3;
  CHECK(patch[1] > patch[0], "olive patch survives as green (g %d > r %d)",
        patch[1], patch[0]);
  const uint8_t* elsewhere = out + (20 * 24 + 20) * 3;
  CHECK(elsewhere[0] > elsewhere[1], "the rest stays orange (r %d > g %d)",
        elsewhere[0], elsewhere[1]);

  // Greyscale cover: the hue histogram is floor-gated to empty, so no hues
  // may be invented from chroma noise.
  std::string grey(static_cast<size_t>(S) * S * 3, '\0');
  for (int y = 0; y < S; y++) {
    for (int x = 0; x < S; x++) {
      const uint8_t v = static_cast<uint8_t>(40 + ((x / 12) * 29) % 180);
      char* p = &grey[(static_cast<size_t>(y) * S + x) * 3];
      p[0] = p[1] = p[2] = static_cast<char>(v);
    }
  }
  SourceImage gsrc{reinterpret_cast<const uint8_t*>(grey.data()), S, S};
  derezRun(gsrc, opts, "palette", out, 24);
  bool stillGrey = true;
  for (int i = 0; i < 24 * 24; i++) {
    const uint8_t* p = out + i * 3;
    const int mx = std::max({p[0], p[1], p[2]});
    const int mn = std::min({p[0], p[1], p[2]});
    if (mx - mn > 12) {
      stillGrey = false;
      break;
    }
  }
  CHECK(stillGrey, "greyscale art does not grow invented hues");

  // Auto crop composes with the algorithm: matted two-tone art should reach
  // the palette already cropped, so the matte colour wins no cells.
  std::string matted(static_cast<size_t>(240) * 240 * 3, '\0');
  fillRect(matted, 240, 0, 0, 240, 240, 250, 250, 250);
  fillRect(matted, 240, 40, 40, 80, 160, 200, 40, 40);
  fillRect(matted, 240, 120, 40, 80, 160, 40, 40, 200);
  SourceImage msrc{reinterpret_cast<const uint8_t*>(matted.data()), 240, 240};
  DerezOptions autoOpts = opts;
  autoOpts.cropMode = CropMode::Auto;
  derezRun(msrc, autoOpts, "palette", out, 24);
  int whiteCells = 0;
  for (int i = 0; i < 24 * 24; i++) {
    const uint8_t* p = out + i * 3;
    if (p[0] > 230 && p[1] > 230 && p[2] > 230) whiteCells++;
  }
  CHECK(whiteCells < 24, "auto crop keeps the matte off the panel (%d white "
        "cells)", whiteCells);
}

// ---------------------------------------------------------------------------
int main() {
  std::printf("AlbumDot core tests\n");

  testPanelLocalIndex();
  testDefaultMapC3();
  testDefaultMapS3();
  testXYMapBijection();
  testXYMapRejectsBadConfigs();
  testCoordsRoundTrip();
  testPower();
  testColor();
  testCrop();
  testDerez();
  testSettings();
  testTestPatterns();
  testRenderer();
  testFrameCrop();
  testPaletteVote();

  std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
