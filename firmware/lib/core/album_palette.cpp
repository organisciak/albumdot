#include "album_palette.h"

#include <cstring>

namespace album {

namespace {

constexpr int kBasePalette = 6;   // popularity-picked entries
constexpr int kReserved = 2;      // hue-reserved extras
constexpr int kMaxPalette = kBasePalette + kReserved;

constexpr int kChromaFloor = 20;  // ~0.08 in unit space; ABSOLUTE, see header
constexpr float kMinHueSep = 55.0f;  // degrees from every already-taken hue

// Colour histogram at 8 levels per channel (512 bins). Coarse on purpose:
// the bin's mean colour recovers precision, the binning only has to group
// "the same colour" together, and 512 bins keeps the table at ~10 KB of BSS
// instead of the 80 KB a 16-level cube would cost on-chip.
struct ColorBin {
  uint32_t count;
  uint32_t weight;  // count-equivalents x256, chroma-boosted
  uint32_t r, g, b;
};
ColorBin g_bins[512];

// Hue histogram, 10-degree bins, chroma-weighted, floor-gated.
struct HueBin {
  uint32_t weight;
  uint32_t r, g, b, n;
};
HueBin g_hue[36];

inline int chromaOf(const uint8_t* p) {
  int mx = p[0] > p[1] ? p[0] : p[1];
  if (p[2] > mx) mx = p[2];
  int mn = p[0] < p[1] ? p[0] : p[1];
  if (p[2] < mn) mn = p[2];
  return mx - mn;
}

/** Hue in degrees, only meaningful when chroma > 0. */
float hueOf(const uint8_t* p) {
  const int r = p[0], g = p[1], b = p[2];
  int mx = r > g ? r : g;
  if (b > mx) mx = b;
  int mn = r < g ? r : g;
  if (b < mn) mn = b;
  const float d = static_cast<float>(mx - mn);
  if (d <= 0) return 0;
  float h;
  if (mx == r) {
    h = (g - b) / d;
    if (h < 0) h += 6.0f;
  } else if (mx == g) {
    h = (b - r) / d + 2.0f;
  } else {
    h = (r - g) / d + 4.0f;
  }
  return h * 60.0f;
}

inline float hueDistance(float a, float b) {
  float d = a - b;
  while (d > 180.0f) d -= 360.0f;
  while (d < -180.0f) d += 360.0f;
  return d < 0 ? -d : d;
}

}  // namespace

void derezPaletteVote(const SourceImage& src, const CropRect& crop,
                      uint8_t* out, int outN) {
  memset(g_bins, 0, sizeof(g_bins));
  memset(g_hue, 0, sizeof(g_hue));

  // --- 1. sample the crop into the histograms ---------------------------
  // Stride keeps this at ~9k samples regardless of crop size; the palette
  // does not improve past that.
  const int stepX = crop.w / 96 > 1 ? crop.w / 96 : 1;
  const int stepY = crop.h / 96 > 1 ? crop.h / 96 : 1;

  for (int y = crop.y; y < crop.y + crop.h; y += stepY) {
    for (int x = crop.x; x < crop.x + crop.w; x += stepX) {
      const uint8_t* p = src.at(x, y);
      const int c = chromaOf(p);

      ColorBin& cb = g_bins[((p[0] >> 5) << 6) | ((p[1] >> 5) << 3) | (p[2] >> 5)];
      cb.count++;
      cb.weight += 256 + 2 * c;  // bias toward saturated: identity > background
      cb.r += p[0];
      cb.g += p[1];
      cb.b += p[2];

      if (c >= kChromaFloor) {
        HueBin& hb = g_hue[static_cast<int>(hueOf(p) / 10.0f) % 36];
        hb.weight += c;
        hb.r += p[0];
        hb.g += p[1];
        hb.b += p[2];
        hb.n++;
      }
    }
  }

  // --- 2. base palette: heaviest bins, deduplicated ----------------------
  uint8_t palette[kMaxPalette][3];
  int paletteN = 0;
  bool used[512] = {false};

  for (int slot = 0; slot < kBasePalette; slot++) {
    int best = -1;
    uint32_t bestW = 0;
    for (int i = 0; i < 512; i++) {
      if (used[i] || g_bins[i].count == 0 || g_bins[i].weight <= bestW) continue;
      const int mr = g_bins[i].r / g_bins[i].count;
      const int mg = g_bins[i].g / g_bins[i].count;
      const int mb = g_bins[i].b / g_bins[i].count;
      bool near = false;
      for (int p = 0; p < paletteN; p++) {
        const int dr = mr - palette[p][0], dg = mg - palette[p][1],
                  db = mb - palette[p][2];
        if (dr * dr + dg * dg + db * db < 40 * 40) {
          near = true;
          break;
        }
      }
      if (near) {
        used[i] = true;  // absorbed by an existing entry
        continue;
      }
      best = i;
      bestW = g_bins[i].weight;
    }
    if (best < 0) break;
    used[best] = true;
    palette[paletteN][0] = static_cast<uint8_t>(g_bins[best].r / g_bins[best].count);
    palette[paletteN][1] = static_cast<uint8_t>(g_bins[best].g / g_bins[best].count);
    palette[paletteN][2] = static_cast<uint8_t>(g_bins[best].b / g_bins[best].count);
    paletteN++;
  }

  if (paletteN == 0) {  // degenerate source; emit black rather than garbage
    memset(out, 0, static_cast<size_t>(outN) * outN * 3);
    return;
  }

  // --- 3. hue reservation ------------------------------------------------
  // Guarantee minority hues a seat the popularity vote denied them. On a
  // greyscale cover the hue histogram is empty (floor-gated), so zero slots
  // are reserved rather than hues invented from chroma noise.
  float takenHues[kMaxPalette + 1];
  int takenN = 0;
  {
    int dom = -1;
    uint32_t domW = 0;
    for (int i = 0; i < 36; i++) {
      if (g_hue[i].weight > domW) {
        dom = i;
        domW = g_hue[i].weight;
      }
    }
    if (dom >= 0) takenHues[takenN++] = dom * 10.0f + 5.0f;
  }

  for (int r = 0; r < kReserved && takenN > 0 && paletteN < kMaxPalette; r++) {
    int best = -1;
    uint32_t bestW = 0;
    for (int i = 0; i < 36; i++) {
      if (g_hue[i].weight <= bestW || g_hue[i].n == 0) continue;
      const float centre = i * 10.0f + 5.0f;
      bool farEnough = true;
      for (int t = 0; t < takenN; t++) {
        if (hueDistance(centre, takenHues[t]) < kMinHueSep) {
          farEnough = false;
          break;
        }
      }
      if (!farEnough) continue;
      best = i;
      bestW = g_hue[i].weight;
    }
    if (best < 0) break;

    const uint8_t cand[3] = {static_cast<uint8_t>(g_hue[best].r / g_hue[best].n),
                             static_cast<uint8_t>(g_hue[best].g / g_hue[best].n),
                             static_cast<uint8_t>(g_hue[best].b / g_hue[best].n)};
    takenHues[takenN++] = best * 10.0f + 5.0f;

    bool dup = false;
    for (int p = 0; p < paletteN; p++) {
      const int dr = cand[0] - palette[p][0], dg = cand[1] - palette[p][1],
                db = cand[2] - palette[p][2];
      if (dr * dr + dg * dg + db * db < 30 * 30) {
        dup = true;  // popularity already found this colour
        break;
      }
    }
    if (dup) continue;
    palette[paletteN][0] = cand[0];
    palette[paletteN][1] = cand[1];
    palette[paletteN][2] = cand[2];
    paletteN++;
  }

  // --- 4. per-cell vote ---------------------------------------------------
  // Map every pixel in the cell to its nearest palette entry and take the
  // winner, weighting votes by chroma so a few vivid pixels beat a bland
  // majority. Flat, crisp blocks — what the panel renders well.
  for (int oy = 0; oy < outN; oy++) {
    for (int ox = 0; ox < outN; ox++) {
      int cx0 = crop.x + (ox * crop.w) / outN;
      int cx1 = crop.x + ((ox + 1) * crop.w) / outN;
      int cy0 = crop.y + (oy * crop.h) / outN;
      int cy1 = crop.y + ((oy + 1) * crop.h) / outN;
      if (cx1 <= cx0) cx1 = cx0 + 1;
      if (cy1 <= cy0) cy1 = cy0 + 1;

      uint32_t votes[kMaxPalette] = {0};
      for (int y = cy0; y < cy1; y++) {
        for (int x = cx0; x < cx1; x++) {
          const uint8_t* p = src.at(x, y);
          int bestP = 0;
          int bestD = 0x7fffffff;
          for (int pi = 0; pi < paletteN; pi++) {
            const int dr = p[0] - palette[pi][0], dg = p[1] - palette[pi][1],
                      db = p[2] - palette[pi][2];
            const int d = dr * dr + dg * dg + db * db;
            if (d < bestD) {
              bestD = d;
              bestP = pi;
            }
          }
          votes[bestP] += 256 + 2 * chromaOf(p);
        }
      }

      int winner = 0;
      for (int pi = 1; pi < paletteN; pi++) {
        if (votes[pi] > votes[winner]) winner = pi;
      }
      uint8_t* o = out + (static_cast<size_t>(oy) * outN + ox) * 3;
      o[0] = palette[winner][0];
      o[1] = palette[winner][1];
      o[2] = palette[winner][2];
    }
  }
}

}  // namespace album
