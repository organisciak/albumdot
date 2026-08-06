#pragma once

#include <Arduino.h>

#include <cstdint>

#include "decode.h"

// Shared between the format-specific decoders.
//
// JPEGDEC and PNGdec both #define INTELSHORT, INTELLONG, MOTOSHORT and
// MOTOLONG, with DIFFERENT definitions — JPEGDEC's are unaligned-load casts,
// PNGdec's are byte-assembled. Including both headers in one translation unit
// silently gives whichever was included second to any inline code that
// follows. That is a correctness hazard rather than mere warning noise, so
// each decoder gets its own translation unit and they never meet.

namespace album {

/**
 * Where a decode is currently writing.
 *
 * The libraries' draw callbacks are plain C function pointers with no
 * user-data argument, so the destination has to reach them out of band.
 * Uploads are serialised by the web handler and `busy` enforces that; this
 * stops being safe the moment decoding moves off the request path.
 */
struct DecodeTarget {
  uint8_t* dst = nullptr;
  int dstW = 0, dstH = 0;
  int srcW = 0, srcH = 0;  // dimensions the decoder is emitting
  bool busy = false;
};

DecodeTarget& decodeTarget();

inline void decodePutPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
  DecodeTarget& t = decodeTarget();
  if (!t.dst || x < 0 || y < 0 || x >= t.dstW || y >= t.dstH) return;
  uint8_t* p = t.dst + (static_cast<size_t>(y) * t.dstW + x) * 3;
  p[0] = r;
  p[1] = g;
  p[2] = b;
}

/** Map a coordinate in the decoder's output space onto the target grid. */
inline int decodeMapCoord(int v, int fromSize, int toSize) {
  if (fromSize == toSize || fromSize <= 0) return v;
  return static_cast<int>((static_cast<int64_t>(v) * toSize) / fromSize);
}

/**
 * True when source coordinate `v` is the first one to land on its target
 * cell — i.e. the sample to keep when shrinking. This is the subsample
 * documented in decode.h: crude on its own, invisible after the box filter
 * that follows it.
 */
inline bool decodeKeep(int v, int fromSize, int toSize) {
  if (fromSize == toSize || fromSize <= 0) return true;
  if (v == 0) return true;
  return decodeMapCoord(v, fromSize, toSize) !=
         decodeMapCoord(v - 1, fromSize, toSize);
}

/** Target dimensions: preserve aspect ratio, longest side capped. */
void decodeFitTarget(int w, int h, int cap, int& tw, int& th);

// Format-specific entry points, each compiled alone with only its own
// library's headers.
bool decodeJpegBuffer(const uint8_t* data, size_t len, DecodedImage& out,
                      String& err);
bool decodePngBuffer(const uint8_t* data, size_t len, DecodedImage& out,
                     String& err);

}  // namespace album
