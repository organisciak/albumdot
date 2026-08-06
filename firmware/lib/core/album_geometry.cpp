#include "album_geometry.h"

namespace album {

int panelLocalIndex(int lx, int ly, const PanelLayout& layout) {
  const int n = kPanelN;
  if (layout.flipX) lx = n - 1 - lx;
  if (layout.flipY) ly = n - 1 - ly;

  if (!layout.vertical) {
    // Chain walks across a row, then steps to the next row down.
    int col = lx;
    if (layout.serpentine && (ly & 1)) col = n - 1 - col;
    return ly * n + col;
  }
  // Chain walks down a column, then steps to the next column right.
  int row = ly;
  if (layout.serpentine && (lx & 1)) row = n - 1 - row;
  return lx * n + row;
}

PanelMap defaultPanelMap(const int8_t* gpios, int gpioCount, int txChannels) {
  PanelMap m;
  m.panelsX = kMaxPanelsX;
  m.panelsY = kMaxPanelsY;

  // Count usable data lines: capped by configured pins, by silicon TX
  // channels, and by the number of panel columns there are to drive.
  int usable = 0;
  for (int i = 0; i < gpioCount && i < kMaxOutputs; i++) {
    if (gpios[i] >= 0) usable++;
  }
  if (usable > txChannels) usable = txChannels;
  if (usable > m.panelsX) usable = m.panelsX;
  if (usable < 1) usable = 1;

  m.outputCount = static_cast<uint8_t>(usable);

  // One column per output, with any surplus columns daisy-chained onto the
  // LAST output. With 3 columns on 2 channels that yields 192 + 384 — the
  // soldered reality on the C3 breadboard, where column 2's data out feeds
  // column 3's data in. Splitting 288/288 would even out the two chains but
  // costs a cut mid-column to buy about 3 ms.
  int col = 0;
  for (int o = 0; o < usable; o++) {
    m.outputs[o].gpio = gpios[o];
    const bool isLast = (o == usable - 1);
    const int colsForThis = isLast ? (m.panelsX - col) : 1;

    uint8_t n = 0;
    for (int c = 0; c < colsForThis; c++, col++) {
      // Bottom-up within each column: grid row panelsY-1 first.
      for (int gy = m.panelsY - 1; gy >= 0; gy--) {
        m.outputs[o].panels[n++] = static_cast<uint8_t>(gy * m.panelsX + col);
      }
    }
    m.outputs[o].panelCount = n;
  }
  return m;
}

bool XYMap::build(const PanelMap& map) {
  valid_ = false;
  error_ = "";

  if (map.panelsX < 1 || map.panelsX > kMaxPanelsX || map.panelsY < 1 ||
      map.panelsY > kMaxPanelsY) {
    error_ = "panel grid out of range";
    return false;
  }
  if (map.outputCount < 1 || map.outputCount > kMaxOutputs) {
    error_ = "output count out of range";
    return false;
  }

  width_ = map.panelsX * kPanelN;
  height_ = map.panelsY * kPanelN;
  outputCount_ = map.outputCount;

  const int totalPanels = map.panelsX * map.panelsY;

  // Every panel must appear on exactly one output, exactly once — otherwise
  // some part of the image silently maps nowhere.
  bool seen[kMaxPanels] = {false};
  int seenCount = 0;
  uint16_t cursor = 0;

  for (int o = 0; o < map.outputCount; o++) {
    const OutputConfig& out = map.outputs[o];
    outputStart_[o] = cursor;
    outputLen_[o] = static_cast<uint16_t>(out.panelCount * kPanelLeds);

    if (out.panelCount > totalPanels) {
      error_ = "output claims more panels than the grid has";
      return false;
    }

    for (int p = 0; p < out.panelCount; p++) {
      const int gi = out.panels[p];
      if (gi < 0 || gi >= totalPanels) {
        error_ = "panel index outside the grid";
        return false;
      }
      if (seen[gi]) {
        error_ = "panel listed on more than one output";
        return false;
      }
      seen[gi] = true;
      seenCount++;

      const int gx = gi % map.panelsX;
      const int gy = gi / map.panelsX;
      const uint16_t base = cursor + static_cast<uint16_t>(p * kPanelLeds);

      for (int ly = 0; ly < kPanelN; ly++) {
        for (int lx = 0; lx < kPanelN; lx++) {
          const int x = gx * kPanelN + lx;
          const int y = gy * kPanelN + ly;
          lut_[y * width_ + x] =
              base + static_cast<uint16_t>(panelLocalIndex(lx, ly, map.layout));
        }
      }
    }
    cursor = static_cast<uint16_t>(cursor + outputLen_[o]);
  }

  for (int o = map.outputCount; o < kMaxOutputs; o++) {
    outputStart_[o] = cursor;
    outputLen_[o] = 0;
  }

  if (seenCount != totalPanels) {
    error_ = "not every panel is assigned to an output";
    return false;
  }

  ledCount_ = cursor;
  valid_ = true;
  error_ = "";
  return true;
}

bool XYMap::coords(uint16_t i, int& x, int& y) const {
  if (!valid_) return false;
  for (int yy = 0; yy < height_; yy++) {
    for (int xx = 0; xx < width_; xx++) {
      if (lut_[yy * width_ + xx] == i) {
        x = xx;
        y = yy;
        return true;
      }
    }
  }
  return false;
}

}  // namespace album
