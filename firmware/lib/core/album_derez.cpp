#include "album_derez.h"

#include <cstring>

#include "album_framecrop.h"
#include "album_palette.h"

namespace album {

CropRect computeCrop(int srcW, int srcH, CropMode mode, const CropRect& manual) {
  CropRect r;
  if (srcW <= 0 || srcH <= 0) return r;

  switch (mode) {
    case CropMode::Manual: {
      r = manual;
      if (r.w <= 0 || r.h <= 0) {  // unset manual rect: behave like Fill
        return computeCrop(srcW, srcH, CropMode::Fill, manual);
      }
      if (r.x < 0) r.x = 0;
      if (r.y < 0) r.y = 0;
      if (r.x > srcW - 1) r.x = srcW - 1;
      if (r.y > srcH - 1) r.y = srcH - 1;
      if (r.x + r.w > srcW) r.w = srcW - r.x;
      if (r.y + r.h > srcH) r.h = srcH - r.y;
      return r;
    }
    case CropMode::Fit:
      // Whole image; the caller letterboxes into the square face.
      r.x = 0;
      r.y = 0;
      r.w = srcW;
      r.h = srcH;
      return r;
    case CropMode::Fill:
    default: {
      const int side = srcW < srcH ? srcW : srcH;
      r.w = side;
      r.h = side;
      r.x = (srcW - side) / 2;
      r.y = (srcH - side) / 2;
      return r;
    }
  }
}

namespace {

/** Source-space bounds of output cell (ox, oy). Half-open on the far edge. */
struct Cell {
  int x0, y0, x1, y1;
};
inline Cell cellBounds(const CropRect& crop, int ox, int oy, int outN) {
  Cell c;
  c.x0 = crop.x + (ox * crop.w) / outN;
  c.x1 = crop.x + ((ox + 1) * crop.w) / outN;
  c.y0 = crop.y + (oy * crop.h) / outN;
  c.y1 = crop.y + ((oy + 1) * crop.h) / outN;
  // A source smaller than the output leaves empty cells; give them one pixel.
  if (c.x1 <= c.x0) c.x1 = c.x0 + 1;
  if (c.y1 <= c.y0) c.y1 = c.y0 + 1;
  return c;
}

// --- box average ----------------------------------------------------------
// The faithful default. Every output pixel is the mean of its source region,
// which is what "shrink this image" means when nobody is being clever.
void derezBoxAverage(const SourceImage& src, const CropRect& crop, uint8_t* out,
                     int outN) {
  for (int oy = 0; oy < outN; oy++) {
    for (int ox = 0; ox < outN; ox++) {
      const Cell c = cellBounds(crop, ox, oy, outN);
      uint32_t r = 0, g = 0, b = 0, n = 0;
      for (int y = c.y0; y < c.y1; y++) {
        for (int x = c.x0; x < c.x1; x++) {
          const uint8_t* p = src.at(x, y);
          r += p[0];
          g += p[1];
          b += p[2];
          n++;
        }
      }
      uint8_t* o = out + (oy * outN + ox) * 3;
      if (n == 0) {
        o[0] = o[1] = o[2] = 0;
      } else {
        o[0] = static_cast<uint8_t>(r / n);
        o[1] = static_cast<uint8_t>(g / n);
        o[2] = static_cast<uint8_t>(b / n);
      }
    }
  }
}

// --- nearest neighbour ----------------------------------------------------
// One sample per output pixel, taken from the centre of the cell. Crunchy
// and aliased on purpose — some covers, especially flat-colour and
// high-contrast graphic ones, survive this far better than averaging, which
// mushes their contrast toward grey.
void derezNearest(const SourceImage& src, const CropRect& crop, uint8_t* out,
                  int outN) {
  for (int oy = 0; oy < outN; oy++) {
    for (int ox = 0; ox < outN; ox++) {
      const int sx = crop.x + ((2 * ox + 1) * crop.w) / (2 * outN);
      const int sy = crop.y + ((2 * oy + 1) * crop.h) / (2 * outN);
      const uint8_t* p = src.at(sx, sy);
      uint8_t* o = out + (oy * outN + ox) * 3;
      o[0] = p[0];
      o[1] = p[1];
      o[2] = p[2];
    }
  }
}

// -------------------------------------------------------------------------
// Registry. First entry is the default.
//
// Still to come (docs/DESIGN.md section 5) — each is one function plus one
// row here, which is the whole point of the table:
//   fs-dither  box average then Floyd-Steinberg error diffusion
//   bayer      ordered dither, the calmer variant of the above
const DerezAlgorithm kAlgorithms[] = {
    {"box", "Box average",
     "Each pixel is the mean of its source region. Faithful and smooth — the "
     "right default.",
     derezBoxAverage},
    {"nearest", "Nearest neighbour",
     "One sample per pixel. Crunchy and aliased; flat-colour and graphic "
     "covers often read better this way.",
     derezNearest},
    {"palette", "Palette vote",
     "Builds a small palette of the album's identity colours (slots reserved "
     "for minority hues) and snaps each cell to it by vote. Flat, crisp "
     "blocks that keep the colours averaging loses. Pairs well with auto "
     "crop.",
     derezPaletteVote},
};
constexpr int kAlgorithmCount = sizeof(kAlgorithms) / sizeof(kAlgorithms[0]);

}  // namespace

const DerezAlgorithm* derezAlgorithms(int& countOut) {
  countOut = kAlgorithmCount;
  return kAlgorithms;
}

const DerezAlgorithm* derezFind(const char* id) {
  if (!id) return nullptr;
  for (int i = 0; i < kAlgorithmCount; i++) {
    if (std::strcmp(kAlgorithms[i].id, id) == 0) return &kAlgorithms[i];
  }
  return nullptr;
}

const char* derezDefaultId() { return kAlgorithms[0].id; }

const DerezAlgorithm* derezRun(const SourceImage& src, const DerezOptions& opts,
                               const char* algoId, uint8_t* out, int outN) {
  std::memset(out, 0, static_cast<size_t>(outN) * outN * 3);
  if (!src.valid()) return nullptr;

  const DerezAlgorithm* algo = derezFind(algoId);
  if (!algo) algo = &kAlgorithms[0];

  // Auto crop needs pixel access (it detects the matte), so it cannot go
  // through the geometry-only computeCrop. It degrades to the full image on
  // full-bleed art, which is exactly Fit's behaviour.
  const CropRect crop =
      (opts.cropMode == CropMode::Auto)
          ? frameCrop(src)
          : computeCrop(src.w, src.h, opts.cropMode, opts.manualCrop);
  if (crop.w <= 0 || crop.h <= 0) return algo;

  algo->run(src, crop, out, outN);
  applyColorPost(out, outN * outN, opts.post);
  return algo;
}

}  // namespace album
