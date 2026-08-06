#include "led_output.h"

#include <Arduino.h>

// NeoPixelBus 2.8.4 against ESP-IDF 5.4 (arduino-esp32 3.x) has two traps,
// both encountered the hard way on this board:
//
// 1. Its classic RMT methods use the LEGACY rmt driver (rmt_driver_install).
//    IDF 5 installs a static-constructor tripwire that calls abort() when the
//    legacy and new (driver_ng) RMT drivers are both linked into one image —
//    and the Arduino core links driver_ng. Result: a boot loop that never
//    reaches setup(). So the RMT methods are unusable here, full stop.
//
// 2. The LCD-peripheral method used instead calls gpio_hal_iomux_func_sel(),
//    an IDF-internal helper that 5.4 removed. The name is non-dependent
//    inside a template, so it must resolve at parse time. PIN_FUNC_SELECT is
//    the macro that replaced it — same arguments, same effect — shimmed
//    below before the library header is included.
//
// The silver lining: the LCD_CAM peripheral is the *better* driver for this
// project — it clocks up to 8 lanes simultaneously via DMA (docs/DESIGN.md
// section 1 wanted exactly this), pins stay runtime constructor arguments,
// and the RMT peripheral stays free. Revisit both points when NeoPixelBus
// ships an IDF 5.4-targeted release.
#include <soc/io_mux_reg.h>
#ifndef gpio_hal_iomux_func_sel
#define gpio_hal_iomux_func_sel(reg, func) PIN_FUNC_SELECT(reg, func)
#endif

#include <NeoPixelBus.h>

namespace album {

namespace {

// One lane of the shared LCD peripheral per chain. All instances mux onto
// the same DMA engine; a frame is clocked out when every registered lane has
// had Show() called — which LedOutput::show() does back-to-back.
using LcdBus = NeoPixelBus<NeoRgbFeature, NeoEsp32LcdX8Ws2812xMethod>;

}  // namespace

struct LedOutput::Chain {
  LcdBus* bus = nullptr;
  uint16_t start = 0;   // first global LED index this chain owns
  uint16_t length = 0;
  ~Chain() { delete bus; }
};

int LedOutput::maxParallelOutputs() { return 8; }  // LCD X8 lanes

LedOutput::~LedOutput() { end(); }

void LedOutput::end() {
  for (int i = 0; i < kMaxOutputs; i++) {
    delete chains_[i];
    chains_[i] = nullptr;
  }
  outputCount_ = 0;
  ledCount_ = 0;
}

bool LedOutput::begin(const PanelMap& panels, const XYMap& map) {
  end();
  if (!map.valid()) {
    log_e("panel map invalid: %s", map.error());
    return false;
  }

  int made = 0;
  for (int o = 0; o < map.outputCount() && o < kMaxOutputs; o++) {
    const uint16_t len = map.outputLength(o);
    const int8_t pin = panels.outputs[o].gpio;
    if (len == 0) continue;
    if (pin < 0) {
      log_w("output %d has no pin; %u LEDs will not be driven", o, len);
      continue;
    }

    Chain* c = new (std::nothrow) Chain();
    if (!c) return false;
    c->start = map.outputStart(o);
    c->length = len;
    c->bus = new (std::nothrow) LcdBus(len, static_cast<uint8_t>(pin));
    if (!c->bus) {
      delete c;
      log_e("output %d: bus allocation failed (%u LEDs)", o, len);
      return false;
    }
    c->bus->Begin();
    chains_[o] = c;
    made++;
    log_i("output %d: GPIO %d, %u LEDs, global [%u, %u)", o, pin, len, c->start,
          c->start + len);
  }

  outputCount_ = made;
  ledCount_ = map.ledCount();
  return made > 0;
}

void LedOutput::show(const uint8_t* wire, int ledCount) {
  for (int o = 0; o < kMaxOutputs; o++) {
    Chain* c = chains_[o];
    if (!c) continue;
    for (uint16_t i = 0; i < c->length; i++) {
      const int global = c->start + i;
      if (global >= ledCount) break;
      const uint8_t* p = wire + static_cast<size_t>(global) * 3;
      // NeoRgbFeature writes these three bytes to the lane in this order, so
      // the renderer's colour-order permutation survives untouched.
      c->bus->SetPixelColor(i, RgbColor(p[0], p[1], p[2]));
    }
  }
  // The mux latches the frame once every registered lane has shown; calling
  // them back-to-back keeps the lanes in one DMA transaction.
  for (int o = 0; o < kMaxOutputs; o++) {
    if (chains_[o]) chains_[o]->bus->Show();
  }
}

bool LedOutput::ready() const {
  for (int o = 0; o < kMaxOutputs; o++) {
    if (chains_[o] && !chains_[o]->bus->CanShow()) return false;
  }
  return true;
}

}  // namespace album
