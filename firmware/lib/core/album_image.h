#pragma once
#include <cstddef>
#include <cstdint>

// Source-image and crop types shared by the decoder and the derez
// algorithms.
//
// WHY A RANDOM-ACCESS BUFFER RATHER THAN STRIP ACCUMULATORS
//
// JPEGDEC hands back MCU strips, and the obvious design accumulates those
// straight into 24x24 box-filter bins — no full bitmap ever held. That works
// beautifully for box average and rules out everything else: dominant-colour
// k-means needs to revisit a cell's pixels repeatedly, and error-diffusion
// dithering needs neighbours that a forward-only strip walk has already
// discarded.
//
// So the decoder instead uses JPEGDEC's built-in 1/2, 1/4, 1/8 scaling to
// land an intermediate buffer that is small enough to hold whole and large
// enough to downscale well: capped at ALBUM_DEREZ_MAX_SRC per side (128 on
// the C3's ~200 KB of post-WiFi heap, 256 where PSRAM exists). At 128x128
// into 24x24 there are still ~28 source pixels behind every output pixel,
// which is more than enough for any algorithm here.

namespace album {

#ifndef ALBUM_DEREZ_MAX_SRC
#define ALBUM_DEREZ_MAX_SRC 128
#endif

constexpr int kMaxSourceSide = ALBUM_DEREZ_MAX_SRC;

/** Packed RGB888, row-major, top row first. Non-owning. */
struct SourceImage {
  const uint8_t* rgb = nullptr;
  int w = 0;
  int h = 0;

  bool valid() const { return rgb != nullptr && w > 0 && h > 0; }

  const uint8_t* at(int x, int y) const {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= w) x = w - 1;
    if (y >= h) y = h - 1;
    return rgb + (static_cast<size_t>(y) * w + x) * 3;
  }
};

struct CropRect {
  int x = 0, y = 0, w = 0, h = 0;
};

enum class CropMode : uint8_t {
  Fill = 0,    // centre-crop to square; album art usually already is one
  Fit = 1,     // letterbox, leaving bars the caller fills
  Manual = 2,  // caller supplies the rect (browser pan/zoom)
  Auto = 3,    // flood-fill matte detection finds the artwork (album_framecrop)
};

/**
 * Crop window for a source of the given size.
 *
 * `manual` is used verbatim when mode is Manual, clamped into bounds. For
 * Fill and Fit the result is the largest centred square that satisfies the
 * mode — with Fit that is the whole image, and the caller letterboxes.
 */
CropRect computeCrop(int srcW, int srcH, CropMode mode, const CropRect& manual);

}  // namespace album
