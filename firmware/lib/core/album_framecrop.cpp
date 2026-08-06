#include "album_framecrop.h"

#include <cstring>

namespace album {

namespace {

// tol 0.10 in unit space ~= 26 per-channel-Euclidean in 0..255. The notes'
// sweep found 0.06-0.10 keeps ring-subject and framed covers right; there is
// no single value that also fixes busy greyscale full-bleeds, so this stays
// at the sweep's choice rather than pretending precision.
constexpr int kTolSq = 26 * 26;
constexpr float kRowFrac = 0.05f;    // content fraction that makes a row count
constexpr float kMinSide = 0.25f;    // smallest believable photo, per side
constexpr float kMinMatte = 0.005f;  // less flooded than this = no matte left

// Bit masks over the working region. kMaxSourceSide is 256 -> 8 KB each.
constexpr int kMaskBytes = (kMaxSourceSide * kMaxSourceSide + 7) / 8;
uint8_t g_cand[kMaskBytes];
uint8_t g_fill[kMaskBytes];

inline bool getBit(const uint8_t* m, int i) { return (m[i >> 3] >> (i & 7)) & 1; }
inline void setBit(uint8_t* m, int i) { m[i >> 3] |= 1 << (i & 7); }

/** Median border colour of a region, from a ring of width `e`. Median rather
 *  than mean so a logo or barcode touching the edge cannot drag it. */
void borderColor(const SourceImage& src, const CropRect& r, int e, uint8_t out[3]) {
  static uint16_t hist[3][256];
  memset(hist, 0, sizeof(hist));
  uint32_t n = 0;
  for (int y = r.y; y < r.y + r.h; y++) {
    const bool edgeRow = y < r.y + e || y >= r.y + r.h - e;
    for (int x = r.x; x < r.x + r.w; x++) {
      if (!edgeRow && x >= r.x + e && x < r.x + r.w - e) {
        x = r.x + r.w - e - 1;  // skip the interior of a non-edge row
        continue;
      }
      const uint8_t* p = src.at(x, y);
      hist[0][p[0]]++;
      hist[1][p[1]]++;
      hist[2][p[2]]++;
      n++;
    }
  }
  for (int c = 0; c < 3; c++) {
    uint32_t acc = 0;
    uint8_t med = 0;
    for (int v = 0; v < 256; v++) {
      acc += hist[c][v];
      if (acc * 2 >= n) {
        med = static_cast<uint8_t>(v);
        break;
      }
    }
    out[c] = med;
  }
}

/**
 * Matte mask for `r`: border-coloured AND edge-connected. Fills g_fill
 * (indices relative to the region). Returns the matte fraction.
 *
 * The flood is repeated forward/backward raster sweeps to a fixed point
 * rather than an explicit stack: zero extra memory, and matte shapes (rings
 * around content) converge in a handful of passes. Pathological spirals
 * would be slow — album covers do not contain them.
 */
float matteMask(const SourceImage& src, const CropRect& r) {
  const int w = r.w, h = r.h;
  memset(g_cand, 0, sizeof(g_cand));
  memset(g_fill, 0, sizeof(g_fill));

  uint8_t border[3];
  const int e = (w < h ? w : h) / 80 > 4 ? (w < h ? w : h) / 80 : 4;
  borderColor(src, r, e, border);

  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      const uint8_t* p = src.at(r.x + x, r.y + y);
      const int dr = p[0] - border[0], dg = p[1] - border[1], db = p[2] - border[2];
      if (dr * dr + dg * dg + db * db <= kTolSq) setBit(g_cand, y * w + x);
    }
  }

  // Seed: candidate pixels on the region edge.
  for (int x = 0; x < w; x++) {
    if (getBit(g_cand, x)) setBit(g_fill, x);
    if (getBit(g_cand, (h - 1) * w + x)) setBit(g_fill, (h - 1) * w + x);
  }
  for (int y = 0; y < h; y++) {
    if (getBit(g_cand, y * w)) setBit(g_fill, y * w);
    if (getBit(g_cand, y * w + w - 1)) setBit(g_fill, y * w + w - 1);
  }

  bool changed = true;
  int guard = 0;
  while (changed && guard++ < 256) {
    changed = false;
    for (int y = 0; y < h; y++) {  // forward: pull from left/up
      for (int x = 0; x < w; x++) {
        const int i = y * w + x;
        if (getBit(g_fill, i) || !getBit(g_cand, i)) continue;
        if ((x > 0 && getBit(g_fill, i - 1)) || (y > 0 && getBit(g_fill, i - w))) {
          setBit(g_fill, i);
          changed = true;
        }
      }
    }
    for (int y = h - 1; y >= 0; y--) {  // backward: pull from right/down
      for (int x = w - 1; x >= 0; x--) {
        const int i = y * w + x;
        if (getBit(g_fill, i) || !getBit(g_cand, i)) continue;
        if ((x < w - 1 && getBit(g_fill, i + 1)) ||
            (y < h - 1 && getBit(g_fill, i + w))) {
          setBit(g_fill, i);
          changed = true;
        }
      }
    }
  }

  uint32_t filled = 0;
  const int total = w * h;
  for (int i = 0; i < total; i++) {
    if (getBit(g_fill, i)) filled++;
  }
  return static_cast<float>(filled) / total;
}

/**
 * Longest contiguous run of lines whose content fraction exceeds kRowFrac.
 * A plain bbox of non-matte pixels is unusable — a few stray noise pixels in
 * a corner drag it to the full image — and the *longest* run lets a photo
 * beat detached typography (a 455-row photo beats a 40-row wordmark).
 * Returns false if no run reaches minLen.
 */
bool longestRun(const float* frac, int n, int minLen, int& lo, int& hi) {
  int bestStart = -1, bestLen = 0, start = -1;
  for (int i = 0; i <= n; i++) {
    const bool hit = i < n && frac[i] > kRowFrac;
    if (hit && start < 0) start = i;
    if (!hit && start >= 0) {
      if (i - start > bestLen) {
        bestStart = start;
        bestLen = i - start;
      }
      start = -1;
    }
  }
  if (bestStart < 0 || bestLen < minLen) return false;
  lo = bestStart;
  hi = bestStart + bestLen;
  return true;
}

}  // namespace

CropRect frameCrop(const SourceImage& src, int passes) {
  CropRect full{0, 0, src.w, src.h};
  if (!src.valid() || src.w > kMaxSourceSide || src.h > kMaxSourceSide) {
    return full;
  }

  static float rowFrac[kMaxSourceSide];
  static float colFrac[kMaxSourceSide];

  CropRect cur = full;
  for (int pass = 0; pass < passes; pass++) {
    if (matteMask(src, cur) < kMinMatte) break;  // full-bleed / nothing left

    const int w = cur.w, h = cur.h;
    for (int y = 0; y < h; y++) {
      int content = 0;
      for (int x = 0; x < w; x++) {
        if (!getBit(g_fill, y * w + x)) content++;
      }
      rowFrac[y] = static_cast<float>(content) / w;
    }
    int y0, y1;
    if (!longestRun(rowFrac, h, static_cast<int>(kMinSide * h), y0, y1)) break;

    for (int x = 0; x < w; x++) {
      int content = 0;
      for (int y = y0; y < y1; y++) {
        if (!getBit(g_fill, y * w + x)) content++;
      }
      colFrac[x] = static_cast<float>(content) / (y1 - y0);
    }
    int x0, x1;
    if (!longestRun(colFrac, w, static_cast<int>(kMinSide * w), x0, x1)) break;

    if (y0 == 0 && y1 == h && x0 == 0 && x1 == w) break;  // nothing to peel
    cur = CropRect{cur.x + x0, cur.y + y0, x1 - x0, y1 - y0};
  }

  if (cur.w < kMinSide * src.w || cur.h < kMinSide * src.h) return full;
  return cur;
}

}  // namespace album
