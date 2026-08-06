#include <PNGdec.h>

#include <memory>

#include "decode_internal.h"

// PNG decoding. Compiled alone — see decode_internal.h for why JPEGDEC's
// headers must not appear in this translation unit.
//
// PNGdec has no built-in downscale, so unlike the JPEG path everything is
// reduced by subsampling in the callback. The box filter that follows in the
// derez stage still integrates dozens of samples per output pixel, so the
// difference does not survive to the panel.

namespace album {

namespace {

// One decoded line, widened from RGB565. Bounds the widest PNG that decodes
// fully — beyond this the right edge is dropped rather than overrunning.
// 2048 px is far past any album art in practice.
constexpr int kMaxPngWidth = kMaxSourceSide * 8;
uint16_t g_line[kMaxPngWidth];

int pngDraw(PNGDRAW* d) {
  DecodeTarget& t = decodeTarget();
  if (!decodeKeep(d->y, t.srcH, t.dstH)) return 1;
  const int ty = decodeMapCoord(d->y, t.srcH, t.dstH);

  // Let PNGdec flatten palette, alpha and bit depth into RGB565 for us, then
  // widen. RGB565 drops 3 bits per channel, well below the noise floor of a
  // 24x24 matrix behind a diffuser.
  PNG* png = reinterpret_cast<PNG*>(d->pUser);
  png->getLineAsRGB565(d, g_line, PNG_RGB565_BIG_ENDIAN, 0xffffffff);

  const int usable = d->iWidth < kMaxPngWidth ? d->iWidth : kMaxPngWidth;
  for (int x = 0; x < usable; x++) {
    if (!decodeKeep(x, t.srcW, t.dstW)) continue;
    const int tx = decodeMapCoord(x, t.srcW, t.dstW);
    const uint16_t v = g_line[x];
    const uint8_t r = static_cast<uint8_t>(((v >> 11) & 0x1F) * 255 / 31);
    const uint8_t g = static_cast<uint8_t>(((v >> 5) & 0x3F) * 255 / 63);
    const uint8_t b = static_cast<uint8_t>((v & 0x1F) * 255 / 31);
    decodePutPixel(tx, ty, r, g, b);
  }
  return 1;
}

}  // namespace

bool decodePngBuffer(const uint8_t* data, size_t len, DecodedImage& out,
                     String& err) {
  // Same story as the JPEG side: the PNG object is ~48 KB and the AsyncTCP
  // task stack is 8 KB. Heap it or reboot the device.
  std::unique_ptr<PNG> png(new (std::nothrow) PNG());
  if (!png) {
    err = "not enough memory for the PNG decoder";
    return false;
  }
  if (png->openRAM(const_cast<uint8_t*>(data), static_cast<int>(len), pngDraw) !=
      PNG_SUCCESS) {
    err = "PNG header could not be read";
    return false;
  }

  const int sw = png->getWidth();
  const int sh = png->getHeight();
  if (sw < 1 || sh < 1) {
    png->close();
    err = "PNG reports no dimensions";
    return false;
  }

  int tw = 0, th = 0;
  decodeFitTarget(sw, sh, kMaxSourceSide, tw, th);

  if (!out.allocate(tw, th)) {
    png->close();
    err = "not enough memory to decode this image";
    return false;
  }
  out.setSourceSize(sw, sh);

  DecodeTarget& t = decodeTarget();
  t.dst = out.data();
  t.dstW = tw;
  t.dstH = th;
  t.srcW = sw;
  t.srcH = sh;

  const bool ok = png->decode(png.get(), 0) == PNG_SUCCESS;
  if (!ok) err = "PNG decode failed";
  png->close();
  return ok;
}

}  // namespace album
