#include "album_render.h"

#include <cstring>

namespace album {

void Renderer::configure(const Settings& s, const XYMap& map) {
  map_ = &map;
  if (gamma_.gamma() != s.post.gamma) gamma_.build(s.post.gamma);
  if (!parseColorOrder(s.colorOrder, order_)) {
    order_ = ColorOrder();  // GRB
  }
  power_ = s.power;
  brightness_ = s.brightness < 0 ? 0 : (s.brightness > 1 ? 1 : s.brightness);
}

RenderStats Renderer::render(const uint8_t* image, uint8_t* wire) {
  RenderStats st;
  if (!map_ || !map_->valid() || !image || !wire) return st;

  const int w = map_->width();
  const int h = map_->height();
  const int leds = map_->ledCount();
  st.ledCount = leds;

  std::memset(wire, 0, static_cast<size_t>(leds) * 3);

  // Brightness is a small integer scale; folding it into the gamma lookup
  // would need a rebuilt table on every slider move, so it stays a multiply.
  const uint16_t bright = static_cast<uint16_t>(brightness_ * 255.0f + 0.5f);

  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      const uint8_t* src = image + (static_cast<size_t>(y) * w + x) * 3;
      const uint16_t idx = map_->index(x, y);
      if (idx >= leds) continue;

      uint8_t rgb[3];
      for (int c = 0; c < 3; c++) {
        const uint8_t scaled =
            static_cast<uint8_t>((static_cast<uint16_t>(src[c]) * bright) / 255);
        rgb[c] = gamma_[scaled];
      }
      order_.apply(rgb[0], rgb[1], rgb[2], wire + static_cast<size_t>(idx) * 3);
    }
  }

  const PowerEstimate est = currentLimit(wire, leds, power_);
  st.estimateMA = est.estimateMA;
  st.powerScale = est.scale;
  st.limited = est.limited;

  if (est.limited) {
    if (est.scale <= 0.0f) {
      std::memset(wire, 0, static_cast<size_t>(leds) * 3);
    } else {
      const uint16_t s = static_cast<uint16_t>(est.scale * 256.0f);
      const int n = leds * 3;
      for (int i = 0; i < n; i++) {
        wire[i] = static_cast<uint8_t>((static_cast<uint16_t>(wire[i]) * s) >> 8);
      }
    }
  }
  return st;
}

}  // namespace album
