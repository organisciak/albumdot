#include "led_output.h"

#include <Arduino.h>

// NeoPixelBus 2.8.4's LCD-peripheral method calls gpio_hal_iomux_func_sel(),
// an IDF-internal helper that ESP-IDF 5.4 removed. The call sits inside a
// template but the name does not depend on the template parameter, so it must
// resolve when the header is *parsed* — even though this firmware only ever
// instantiates the RMT methods and never the LCD one.
//
// PIN_FUNC_SELECT is the macro that replaced it: same two arguments, same
// effect. Mapping one onto the other lets the header parse and would remain
// correct if the LCD path were ever instantiated. Revisit when NeoPixelBus
// publishes a release that targets IDF 5.4.
#include <soc/io_mux_reg.h>
#ifndef gpio_hal_iomux_func_sel
#define gpio_hal_iomux_func_sel(reg, func) PIN_FUNC_SELECT(reg, func)
#endif

#include <NeoPixelBus.h>

namespace album {

#ifndef ALBUM_RMT_TX_CHANNELS
#define ALBUM_RMT_TX_CHANNELS 2
#endif

namespace {

// One bus per RMT channel. The channel is part of the type, so each gets its
// own concrete class behind a common interface — the alternative is a switch
// on channel number at every call site.
struct BusBase {
  virtual ~BusBase() {}
  virtual void begin() = 0;
  virtual void setRaw(uint16_t i, const uint8_t rgb[3]) = 0;
  virtual void show() = 0;
  virtual bool canShow() const = 0;
};

template <typename Method>
struct Bus : BusBase {
  NeoPixelBus<NeoRgbFeature, Method> bus;
  Bus(uint16_t count, uint8_t pin) : bus(count, pin) {}
  void begin() override { bus.Begin(); }
  void setRaw(uint16_t i, const uint8_t rgb[3]) override {
    // NeoRgbFeature writes these three bytes to the wire in this order, so
    // the caller's permutation survives untouched.
    bus.SetPixelColor(i, RgbColor(rgb[0], rgb[1], rgb[2]));
  }
  void show() override { bus.Show(); }
  bool canShow() const override {
    return const_cast<NeoPixelBus<NeoRgbFeature, Method>&>(bus).CanShow();
  }
};

BusBase* makeBus(int channel, uint16_t count, uint8_t pin) {
  switch (channel) {
    case 0:
      return new (std::nothrow) Bus<NeoEsp32Rmt0Ws2812xMethod>(count, pin);
    case 1:
      return new (std::nothrow) Bus<NeoEsp32Rmt1Ws2812xMethod>(count, pin);
#if ALBUM_RMT_TX_CHANNELS >= 3
    case 2:
      return new (std::nothrow) Bus<NeoEsp32Rmt2Ws2812xMethod>(count, pin);
#endif
    default:
      return nullptr;
  }
}

}  // namespace

struct LedOutput::Chain {
  BusBase* bus = nullptr;
  uint16_t start = 0;   // first global LED index this chain owns
  uint16_t length = 0;
  ~Chain() { delete bus; }
};

int LedOutput::maxParallelOutputs() { return ALBUM_RMT_TX_CHANNELS; }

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
    if (o >= ALBUM_RMT_TX_CHANNELS) {
      // Refuse rather than silently serialise. A user who wants this can
      // still have it by rewiring into fewer, longer chains — which is
      // faster than sharing a channel anyway.
      log_e("output %d exceeds this chip's %d RMT TX channels; not started", o,
            ALBUM_RMT_TX_CHANNELS);
      continue;
    }

    Chain* c = new (std::nothrow) Chain();
    if (!c) return false;
    c->start = map.outputStart(o);
    c->length = len;
    c->bus = makeBus(o, len, static_cast<uint8_t>(pin));
    if (!c->bus) {
      delete c;
      log_e("output %d: bus allocation failed (%u LEDs)", o, len);
      return false;
    }
    c->bus->begin();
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
      c->bus->setRaw(i, wire + static_cast<size_t>(global) * 3);
    }
  }
  for (int o = 0; o < kMaxOutputs; o++) {
    if (chains_[o]) chains_[o]->bus->show();
  }
}

bool LedOutput::ready() const {
  for (int o = 0; o < kMaxOutputs; o++) {
    if (chains_[o] && !chains_[o]->bus->canShow()) return false;
  }
  return true;
}

}  // namespace album
