#include "album_settings.h"

#include <cstring>

namespace album {

#ifndef ALBUM_PIN_LED0
#define ALBUM_PIN_LED0 -1
#endif
#ifndef ALBUM_PIN_LED1
#define ALBUM_PIN_LED1 -1
#endif
#ifndef ALBUM_PIN_LED2
#define ALBUM_PIN_LED2 -1
#endif
#ifndef ALBUM_RMT_TX_CHANNELS
#define ALBUM_RMT_TX_CHANNELS 2
#endif
#ifndef ALBUM_SUPPLY_MA
#define ALBUM_SUPPLY_MA 850
#endif
#ifndef ALBUM_PER_LED_MA
#define ALBUM_PER_LED_MA 55
#endif
#ifndef ALBUM_IDLE_LED_MA
#define ALBUM_IDLE_LED_MA 1.0
#endif
#ifndef ALBUM_ESP_MA
#define ALBUM_ESP_MA 120
#endif

namespace {
template <int N>
void copyStr(char (&dst)[N], const char* src) {
  if (!src) {
    dst[0] = '\0';
    return;
  }
  std::strncpy(dst, src, N - 1);
  dst[N - 1] = '\0';
}

inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
}  // namespace

Settings defaultSettings() {
  Settings s;
  const int8_t gpios[kMaxOutputs] = {ALBUM_PIN_LED0, ALBUM_PIN_LED1,
                                     ALBUM_PIN_LED2};
  s.panels = defaultPanelMap(gpios, kMaxOutputs, ALBUM_RMT_TX_CHANNELS);

  s.power.budgetMA = ALBUM_SUPPLY_MA;
  s.power.perLedFullWhiteMA = ALBUM_PER_LED_MA;
  s.power.idlePerLedMA = ALBUM_IDLE_LED_MA;
  s.power.controllerMA = ALBUM_ESP_MA;

  copyStr(s.derezAlgorithm, derezDefaultId());
  return s;
}

void sanitize(Settings& s) {
  if (s.hostname[0] == '\0') copyStr(s.hostname, ALBUM_HOSTNAME);
  // mDNS labels: letters, digits and hyphens only, lowercased.
  for (char* p = s.hostname; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') {
      *p = static_cast<char>(*p - 'A' + 'a');
    } else if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') ||
                 *p == '-')) {
      *p = '-';
    }
  }

  s.brightness = clampf(s.brightness, 0.0f, 1.0f);
  s.post.saturation = clampf(s.post.saturation, 0.0f, 3.0f);
  s.post.gamma = clampf(s.post.gamma, 1.0f, 3.5f);

  // Power. A zero budget legitimately means "limiter off", so only negatives
  // are corrected. The upper bound is a sanity rail, not a hardware fact.
  if (s.power.budgetMA < 0) s.power.budgetMA = 0;
  if (s.power.budgetMA > 100000.0f) s.power.budgetMA = 100000.0f;
  s.power.perLedFullWhiteMA = clampf(s.power.perLedFullWhiteMA, 1.0f, 100.0f);
  s.power.idlePerLedMA = clampf(s.power.idlePerLedMA, 0.0f, 10.0f);
  s.power.controllerMA = clampf(s.power.controllerMA, 0.0f, 2000.0f);

  if (!derezFind(s.derezAlgorithm)) copyStr(s.derezAlgorithm, derezDefaultId());

  ColorOrder probeOrder;
  if (!parseColorOrder(s.colorOrder, probeOrder)) copyStr(s.colorOrder, "GRB");

  if (s.cropMode > CropMode::Auto) s.cropMode = CropMode::Fill;

  // Panel map: fall back to the board default rather than run with a map
  // that would index outside the framebuffer.
  XYMap probe;
  if (!probe.build(s.panels)) {
    const int8_t gpios[kMaxOutputs] = {ALBUM_PIN_LED0, ALBUM_PIN_LED1,
                                       ALBUM_PIN_LED2};
    s.panels = defaultPanelMap(gpios, kMaxOutputs, ALBUM_RMT_TX_CHANNELS);
  }
}

}  // namespace album
