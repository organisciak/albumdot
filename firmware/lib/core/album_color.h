#pragma once
#include <cstdint>

// Colour post-processing: the difference between "the image is technically
// on the panel" and "that reads as the album cover from across the room".
// docs/DESIGN.md section 5 argues each of these; this is the implementation.

namespace album {

/**
 * Applied after downscaling, in this order:
 *   1. saturation  — low-res art reads dramatically better slightly
 *                    oversaturated; the detail that carried identity at
 *                    600px is gone, so colour has to do that work.
 *   2. black floor — WS2812Bs cannot do subtle near-blacks. Values that
 *                    would be a soft shadow come out as dim grey static, so
 *                    crush them to genuinely off instead.
 *   3. gamma       — non-negotiable. Without it midtones wash out badly,
 *                    because LED output is linear in duty cycle and human
 *                    perception is not.
 *
 * Gamma is deliberately NOT applied here: it belongs at the very end of the
 * pipeline, after brightness scaling and immediately before the wire, so
 * that the power estimate sees the bytes the LEDs actually receive. See
 * GammaLut and album_power.h.
 */
struct ColorPost {
  float saturation = 1.18f;  // 1.0 = untouched; DESIGN.md suggests +15-20%
  uint8_t blackFloor = 8;    // channel values <= this become 0
  float gamma = 2.2f;
};

/** In-place saturation adjustment around the pixel's own luma. */
void applySaturation(uint8_t& r, uint8_t& g, uint8_t& b, float saturation);

/** Zero the pixel if every channel sits at or below the floor. Applied per
 *  pixel rather than per channel so a deep-but-saturated red survives. */
void applyBlackFloor(uint8_t& r, uint8_t& g, uint8_t& b, uint8_t floorValue);

/** Perceptual luma, 0..1. Rec. 709 weights. Effects that modulate by "how
 *  bright is this pixel" (Luma Throb) share this definition. */
float luma(uint8_t r, uint8_t g, uint8_t b);

/** Run saturation + black floor over a packed RGB888 buffer. */
void applyColorPost(uint8_t* rgb, int pixelCount, const ColorPost& post);

/**
 * Channel order on the wire. WS2812B expects green first, which is why "GRB"
 * is the default and what the C3 breadboard's WLED config reports.
 *
 * Handled in software rather than by the LED library's pixel feature type,
 * because the library picks that at compile time and this needs to be a
 * setting — a mis-ordered strip should be fixable from the web UI, not by a
 * reflash.
 */
struct ColorOrder {
  // Wire byte n carries source channel src[n], where 0=R, 1=G, 2=B.
  uint8_t src[3] = {1, 0, 2};  // GRB

  void apply(uint8_t r, uint8_t g, uint8_t b, uint8_t out[3]) const {
    const uint8_t in[3] = {r, g, b};
    out[0] = in[src[0]];
    out[1] = in[src[1]];
    out[2] = in[src[2]];
  }
};

/** Parse "RGB", "GRB", "BGR", ... Returns false (and leaves `out` untouched)
 *  on anything that is not a permutation of R, G and B. */
bool parseColorOrder(const char* s, ColorOrder& out);

/** Render back to a 4-byte string, e.g. "GRB". */
void colorOrderName(const ColorOrder& o, char out[4]);

/** 256-entry gamma table, rebuilt only when the setting changes. */
class GammaLut {
 public:
  GammaLut() { build(2.2f); }
  void build(float gamma);
  float gamma() const { return gamma_; }
  uint8_t operator[](uint8_t v) const { return table_[v]; }

 private:
  uint8_t table_[256] = {0};
  float gamma_ = 0;
};

}  // namespace album
