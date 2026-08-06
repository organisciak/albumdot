#include <JPEGDEC.h>

#include "decode_internal.h"

// JPEG decoding. Compiled alone — see decode_internal.h for why PNGdec's
// headers must not appear in this translation unit.

namespace album {

namespace {

int jpegDraw(JPEGDRAW* d) {
  DecodeTarget& t = decodeTarget();
  // pPixels is RGB8888 because setPixelType asked for it; JPEGDEC lays that
  // out B, G, R, A in memory.
  const uint8_t* src = reinterpret_cast<const uint8_t*>(d->pPixels);

  for (int j = 0; j < d->iHeight; j++) {
    const int sy = d->y + j;
    if (!decodeKeep(sy, t.srcH, t.dstH)) continue;
    const int ty = decodeMapCoord(sy, t.srcH, t.dstH);

    for (int i = 0; i < d->iWidth; i++) {
      const int sx = d->x + i;
      if (!decodeKeep(sx, t.srcW, t.dstW)) continue;
      const int tx = decodeMapCoord(sx, t.srcW, t.dstW);
      const uint8_t* p = src + (static_cast<size_t>(j) * d->iWidth + i) * 4;
      decodePutPixel(tx, ty, p[2], p[1], p[0]);
    }
  }
  return 1;
}

/**
 * Pick the strongest built-in scale that still leaves the image at or above
 * the cap, so the decoder does as much of the reduction as possible for free.
 * A source above 8x the cap comes out still too large; the draw callback
 * subsamples the remainder.
 */
int chooseJpegScale(int w, int h, int cap, int& outW, int& outH) {
  const int opts[4] = {0, JPEG_SCALE_HALF, JPEG_SCALE_QUARTER,
                       JPEG_SCALE_EIGHTH};
  int best = 0;
  for (int i = 0; i < 4; i++) {
    const int sw = w >> i;
    const int sh = h >> i;
    if (sw < 1 || sh < 1) break;
    best = i;
    if (sw <= cap && sh <= cap) break;  // small enough already
  }
  outW = w >> best;
  outH = h >> best;
  if (outW < 1) outW = 1;
  if (outH < 1) outH = 1;
  return opts[best];
}

}  // namespace

bool decodeJpegBuffer(const uint8_t* data, size_t len, DecodedImage& out,
                      String& err) {
  JPEGDEC jpeg;
  if (!jpeg.openRAM(const_cast<uint8_t*>(data), static_cast<int>(len),
                    jpegDraw)) {
    err = "JPEG header could not be read";
    return false;
  }

  const int sw = jpeg.getWidth();
  const int sh = jpeg.getHeight();
  if (sw < 1 || sh < 1) {
    jpeg.close();
    err = "JPEG reports no dimensions";
    return false;
  }

  int scaledW = 0, scaledH = 0;
  const int scaleOpt = chooseJpegScale(sw, sh, kMaxSourceSide, scaledW, scaledH);

  int tw = 0, th = 0;
  decodeFitTarget(scaledW, scaledH, kMaxSourceSide, tw, th);

  if (!out.allocate(tw, th)) {
    jpeg.close();
    err = "not enough memory to decode this image";
    return false;
  }
  out.setSourceSize(sw, sh);

  DecodeTarget& t = decodeTarget();
  t.dst = out.data();
  t.dstW = tw;
  t.dstH = th;
  t.srcW = scaledW;
  t.srcH = scaledH;

  jpeg.setPixelType(RGB8888);
  const bool ok = jpeg.decode(0, 0, scaleOpt) == 1;
  if (!ok) err = "JPEG decode failed";
  jpeg.close();
  return ok;
}

}  // namespace album
