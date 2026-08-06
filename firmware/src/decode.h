#pragma once

#include <Arduino.h>

#include <cstddef>
#include <cstdint>

#include "album_image.h"

// JPEG/PNG -> a random-access RGB888 buffer small enough to hold whole.
//
// SIZING
//
// The buffer is capped at ALBUM_DEREZ_MAX_SRC per side (128 on the C3, where
// roughly 200 KB of heap survives WiFi; 256 where PSRAM exists). JPEGDEC's
// built-in 1/2, 1/4 and 1/8 scaling does most of the reduction inside the
// decoder for free. When even 1/8 of the source still exceeds the cap — a
// source above 1024 px — the draw callback subsamples the surplus by
// skipping pixels rather than averaging them.
//
// That subsample is deliberately crude, and it is fine: the result is then
// box-averaged down to 24x24, so every output pixel still integrates 28 or
// more source samples. Aliasing introduced at the intermediate step is
// filtered right back out by the step that follows it. Spending heap on a
// higher-quality intermediate would buy nothing visible at this output size.

namespace album {

/** Owns its pixel buffer; frees on destruction. Move-only. */
class DecodedImage {
 public:
  DecodedImage() = default;
  ~DecodedImage() { reset(); }
  DecodedImage(const DecodedImage&) = delete;
  DecodedImage& operator=(const DecodedImage&) = delete;

  void reset();
  bool allocate(int w, int h);

  bool valid() const { return rgb_ != nullptr && w_ > 0 && h_ > 0; }
  int width() const { return w_; }
  int height() const { return h_; }
  uint8_t* data() { return rgb_; }
  const uint8_t* data() const { return rgb_; }

  /** Dimensions of the image before it was scaled down to fit. */
  int sourceWidth() const { return srcW_; }
  int sourceHeight() const { return srcH_; }
  void setSourceSize(int w, int h) { srcW_ = w; srcH_ = h; }

  SourceImage view() const { return SourceImage{rgb_, w_, h_}; }

 private:
  uint8_t* rgb_ = nullptr;
  int w_ = 0, h_ = 0;
  int srcW_ = 0, srcH_ = 0;
};

enum class ImageFormat : uint8_t { Unknown, Jpeg, Png };

/** Identify by magic bytes; extensions and content types both lie. */
ImageFormat sniffFormat(const uint8_t* data, size_t len);

/** File extension for a format, for naming the cached original. */
const char* formatExtension(ImageFormat f);

/**
 * Decode `data` into `out`. On failure `err` explains why in terms that can
 * be shown to the user, and `out` is left invalid.
 */
bool decodeImage(const uint8_t* data, size_t len, DecodedImage& out, String& err);

}  // namespace album
