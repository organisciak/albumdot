#include "decode.h"

#include <cstdlib>
#include <cstring>

#include "decode_internal.h"

// Buffer ownership, format sniffing and dispatch. Neither decoder library's
// headers are included here — see decode_internal.h for why they are kept
// apart.

namespace album {

DecodeTarget& decodeTarget() {
  static DecodeTarget target;
  return target;
}

void decodeFitTarget(int w, int h, int cap, int& tw, int& th) {
  if (w <= cap && h <= cap) {
    tw = w;
    th = h;
    return;
  }
  if (w >= h) {
    tw = cap;
    th = h * cap / w;
  } else {
    th = cap;
    tw = w * cap / h;
  }
  if (tw < 1) tw = 1;
  if (th < 1) th = 1;
}

void DecodedImage::reset() {
  if (rgb_) {
    free(rgb_);
    rgb_ = nullptr;
  }
  w_ = h_ = 0;
}

bool DecodedImage::allocate(int w, int h) {
  reset();
  if (w < 1 || h < 1 || w > kMaxSourceSide || h > kMaxSourceSide) return false;
  const size_t bytes = static_cast<size_t>(w) * h * 3;

  // 256x256x3 is 196 KB — far past what internal SRAM can spare once WiFi and
  // the web server are up, so PSRAM is the intended home. Fall back to the
  // internal heap so a smaller image still decodes if PSRAM is absent or
  // exhausted.
#if defined(BOARD_HAS_PSRAM)
  rgb_ = static_cast<uint8_t*>(ps_malloc(bytes));
  if (!rgb_) rgb_ = static_cast<uint8_t*>(malloc(bytes));
#else
  rgb_ = static_cast<uint8_t*>(malloc(bytes));
#endif
  if (!rgb_) return false;
  memset(rgb_, 0, bytes);
  w_ = w;
  h_ = h;
  return true;
}

ImageFormat sniffFormat(const uint8_t* data, size_t len) {
  if (!data || len < 8) return ImageFormat::Unknown;
  // Magic bytes only: filenames and Content-Type headers both lie routinely.
  if (data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
    return ImageFormat::Jpeg;
  }
  static const uint8_t kPng[8] = {0x89, 0x50, 0x4E, 0x47,
                                  0x0D, 0x0A, 0x1A, 0x0A};
  if (memcmp(data, kPng, 8) == 0) return ImageFormat::Png;
  return ImageFormat::Unknown;
}

const char* formatExtension(ImageFormat f) {
  switch (f) {
    case ImageFormat::Jpeg: return "jpg";
    case ImageFormat::Png: return "png";
    default: return "bin";
  }
}

bool decodeImage(const uint8_t* data, size_t len, DecodedImage& out,
                 String& err) {
  out.reset();
  err = "";

  DecodeTarget& target = decodeTarget();
  if (target.busy) {
    err = "another decode is already running";
    return false;
  }

  const ImageFormat fmt = sniffFormat(data, len);
  if (fmt == ImageFormat::Unknown) {
    err = "not a JPEG or PNG";
    return false;
  }

  target.busy = true;
  const bool ok = (fmt == ImageFormat::Jpeg)
                      ? decodeJpegBuffer(data, len, out, err)
                      : decodePngBuffer(data, len, out, err);
  target.dst = nullptr;
  target.busy = false;

  if (!ok) out.reset();
  return ok;
}

}  // namespace album
