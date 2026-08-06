#include "album_color.h"

#include <cmath>

namespace album {

namespace {
inline uint8_t clamp8(float v) {
  if (v <= 0) return 0;
  if (v >= 255) return 255;
  return static_cast<uint8_t>(v + 0.5f);
}
}  // namespace

float luma(uint8_t r, uint8_t g, uint8_t b) {
  return (0.2126f * r + 0.7152f * g + 0.0722f * b) / 255.0f;
}

void applySaturation(uint8_t& r, uint8_t& g, uint8_t& b, float saturation) {
  if (saturation == 1.0f) return;
  // Push each channel away from (or toward) the pixel's own luma. Cheaper
  // than a round trip through HSV and, because the pivot is luminance
  // rather than the channel mean, it does not shift perceived brightness.
  const float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
  r = clamp8(y + (r - y) * saturation);
  g = clamp8(y + (g - y) * saturation);
  b = clamp8(y + (b - y) * saturation);
}

void applyBlackFloor(uint8_t& r, uint8_t& g, uint8_t& b, uint8_t floorValue) {
  if (floorValue == 0) return;
  if (r <= floorValue && g <= floorValue && b <= floorValue) {
    r = g = b = 0;
  }
}

void applyColorPost(uint8_t* rgb, int pixelCount, const ColorPost& post) {
  for (int i = 0; i < pixelCount; i++) {
    uint8_t* p = rgb + i * 3;
    applySaturation(p[0], p[1], p[2], post.saturation);
    applyBlackFloor(p[0], p[1], p[2], post.blackFloor);
  }
}

bool parseColorOrder(const char* s, ColorOrder& out) {
  if (!s) return false;
  uint8_t src[3];
  bool used[3] = {false, false, false};
  for (int i = 0; i < 3; i++) {
    char c = s[i];
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    int ch;
    switch (c) {
      case 'R': ch = 0; break;
      case 'G': ch = 1; break;
      case 'B': ch = 2; break;
      default: return false;
    }
    if (used[ch]) return false;  // not a permutation
    used[ch] = true;
    src[i] = static_cast<uint8_t>(ch);
  }
  if (s[3] != '\0') return false;
  out.src[0] = src[0];
  out.src[1] = src[1];
  out.src[2] = src[2];
  return true;
}

void colorOrderName(const ColorOrder& o, char out[4]) {
  const char names[3] = {'R', 'G', 'B'};
  for (int i = 0; i < 3; i++) out[i] = names[o.src[i] % 3];
  out[3] = '\0';
}

void GammaLut::build(float gamma) {
  if (gamma < 1.0f) gamma = 1.0f;
  if (gamma > 3.5f) gamma = 3.5f;
  gamma_ = gamma;
  for (int i = 0; i < 256; i++) {
    table_[i] = clamp8(std::pow(i / 255.0f, gamma) * 255.0f);
  }
  // Preserve the endpoints exactly: pow() rounding can otherwise turn full
  // white into 254, which is visible as a tint against a true-white
  // reference and makes the power estimate quietly optimistic.
  table_[0] = 0;
  table_[255] = 255;
}

}  // namespace album
