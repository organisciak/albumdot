#include "album_power.h"

namespace album {

float estimateCurrentMA(const uint8_t* rgb, int numLeds, const PowerConfig& cfg) {
  // Sum every channel; full white across the frame is numLeds * 3 * 255.
  uint32_t sum = 0;
  const int n = numLeds * 3;
  for (int i = 0; i < n; i++) sum += rgb[i];

  const float fullWhiteEquivalents = static_cast<float>(sum) / (3.0f * 255.0f);
  const float modulated = fullWhiteEquivalents * cfg.perLedFullWhiteMA;
  return cfg.controllerMA + numLeds * cfg.idlePerLedMA + modulated;
}

PowerEstimate currentLimit(const uint8_t* rgb, int numLeds, const PowerConfig& cfg) {
  PowerEstimate r;
  r.estimateMA = estimateCurrentMA(rgb, numLeds, cfg);
  r.scale = 1.0f;
  r.limited = false;

  if (cfg.budgetMA <= 0) return r;  // limiter disabled
  if (r.estimateMA <= cfg.budgetMA) return r;

  const float fixed = cfg.controllerMA + numLeds * cfg.idlePerLedMA;
  const float available = cfg.budgetMA - fixed;
  if (available <= 0) {
    // The budget cannot cover the device at rest. Nothing to scale.
    r.scale = 0.0f;
    r.limited = true;
    return r;
  }
  r.scale = available / (r.estimateMA - fixed);
  r.limited = true;
  return r;
}

PowerHeadroom headroom(int numLeds, const PowerConfig& cfg) {
  PowerHeadroom h;
  h.fixedMA = cfg.controllerMA + numLeds * cfg.idlePerLedMA;
  h.availableMA = cfg.budgetMA - h.fixedMA;
  if (h.availableMA < 0) h.availableMA = 0;
  h.fullWhiteMA = numLeds * cfg.perLedFullWhiteMA;
  h.maxWhiteFraction = h.fullWhiteMA > 0 ? h.availableMA / h.fullWhiteMA : 0.0f;
  if (h.maxWhiteFraction > 1.0f) h.maxWhiteFraction = 1.0f;
  return h;
}

}  // namespace album
