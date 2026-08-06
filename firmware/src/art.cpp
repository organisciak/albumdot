#include "art.h"

#include <LittleFS.h>

#include <cstring>

#include "album_derez.h"

namespace album {

namespace {
constexpr const char* kJpegPath = "/art.jpg";
constexpr const char* kPngPath = "/art.png";

template <int N>
void copyStr(char (&dst)[N], const char* src) {
  if (!src) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, N - 1);
  dst[N - 1] = '\0';
}

struct Lock {
  SemaphoreHandle_t m;
  explicit Lock(SemaphoreHandle_t mm) : m(mm) {
    if (m) xSemaphoreTake(m, portMAX_DELAY);
  }
  ~Lock() {
    if (m) xSemaphoreGive(m);
  }
};
}  // namespace

const char* ArtStore::pathFor(ImageFormat fmt) {
  return fmt == ImageFormat::Png ? kPngPath : kJpegPath;
}

bool ArtStore::begin() {
  if (!mutex_) mutex_ = xSemaphoreCreateMutex();
  if (!mutex_) return false;

  // Adopt whatever survived the last boot, so artwork outlives a power cut.
  for (ImageFormat fmt : {ImageFormat::Jpeg, ImageFormat::Png}) {
    const char* path = pathFor(fmt);
    if (!LittleFS.exists(path)) continue;
    File f = LittleFS.open(path, "r");
    if (!f) continue;
    info_.hasOriginal = true;
    info_.originalBytes = f.size();
    copyStr(info_.format, formatExtension(fmt));
    f.close();
    break;
  }
  return true;
}

bool ArtStore::storeFrame(const uint8_t* rgb24) {
  Lock lock(mutex_);
  memcpy(frame_, rgb24, kArtBytes);
  info_.hasArt = true;
  return true;
}

void ArtStore::copyFrame(uint8_t* dst) const {
  Lock lock(mutex_);
  memcpy(dst, frame_, kArtBytes);
}

ArtInfo ArtStore::info() const {
  Lock lock(mutex_);
  return info_;
}

bool ArtStore::writeOriginal(const uint8_t* data, size_t len, ImageFormat fmt) {
  // Only one cached original at a time; drop the other format's file so a
  // JPEG upload cannot leave a stale PNG to be picked up on next boot.
  const char* keep = pathFor(fmt);
  const char* drop = (fmt == ImageFormat::Png) ? kJpegPath : kPngPath;
  if (LittleFS.exists(drop)) LittleFS.remove(drop);

  File f = LittleFS.open(keep, "w");
  if (!f) {
    log_e("could not open %s for writing", keep);
    return false;
  }
  const size_t written = f.write(data, len);
  f.close();
  if (written != len) {
    log_e("short write to %s: %u of %u", keep, written, len);
    LittleFS.remove(keep);
    return false;
  }
  return true;
}

bool ArtStore::setEncoded(const uint8_t* data, size_t len, const Settings& s,
                          String& err) {
  if (!data || len == 0) {
    err = "empty upload";
    return false;
  }
  if (len > kMaxUploadBytes) {
    err = "image is larger than " + String(kMaxUploadBytes / 1024) + " KB";
    return false;
  }

  const ImageFormat fmt = sniffFormat(data, len);
  if (fmt == ImageFormat::Unknown) {
    err = "not a JPEG or PNG";
    return false;
  }

  DecodedImage img;
  if (!decodeImage(data, len, img, err)) return false;

  uint8_t frame[kArtBytes];
  const DerezOptions opts = s.derezOptions();
  const DerezAlgorithm* used =
      derezRun(img.view(), opts, s.derezAlgorithm, frame, kArtN);
  if (!used) {
    err = "derez failed";
    return false;
  }

  storeFrame(frame);

  // Cache the original last: a decode that fails should not replace artwork
  // that currently works.
  const bool cached = writeOriginal(data, len, fmt);

  Lock lock(mutex_);
  info_.hasOriginal = cached;
  info_.originalBytes = cached ? len : 0;
  info_.sourceWidth = img.sourceWidth();
  info_.sourceHeight = img.sourceHeight();
  copyStr(info_.algorithm, used->id);
  copyStr(info_.format, formatExtension(fmt));

  if (!cached) {
    // Not fatal — the picture is up, only the re-derez path is lost.
    err = "displayed, but the original could not be cached (filesystem full?)";
  }
  return true;
}

bool ArtStore::setRaw(const uint8_t* rgb, size_t len, const Settings& s,
                      String& err) {
  if (len != kArtBytes) {
    err = "expected " + String(kArtBytes) + " bytes of RGB888 (" +
          String(kArtN) + "x" + String(kArtN) + "), got " + String(len);
    return false;
  }

  uint8_t frame[kArtBytes];
  memcpy(frame, rgb, kArtBytes);
  // Colour post still runs, so a raw push and an equivalent image upload
  // land on the same pixels rather than differing by saturation and floor.
  applyColorPost(frame, kArtN * kArtN, s.post);
  storeFrame(frame);

  // A raw push has no original, so re-derez is not available afterwards.
  // Drop any stale cached file rather than let the UI offer to re-process
  // artwork that is no longer on screen.
  if (LittleFS.exists(kJpegPath)) LittleFS.remove(kJpegPath);
  if (LittleFS.exists(kPngPath)) LittleFS.remove(kPngPath);

  Lock lock(mutex_);
  info_.hasOriginal = false;
  info_.originalBytes = 0;
  info_.sourceWidth = kArtN;
  info_.sourceHeight = kArtN;
  copyStr(info_.algorithm, "raw");
  copyStr(info_.format, "raw");
  return true;
}

bool ArtStore::reprocess(const Settings& s, String& err) {
  ImageFormat fmt = ImageFormat::Unknown;
  const char* path = nullptr;
  if (LittleFS.exists(kJpegPath)) {
    fmt = ImageFormat::Jpeg;
    path = kJpegPath;
  } else if (LittleFS.exists(kPngPath)) {
    fmt = ImageFormat::Png;
    path = kPngPath;
  } else {
    err = "no cached original to re-process";
    return false;
  }

  File f = LittleFS.open(path, "r");
  if (!f) {
    err = "cached original could not be opened";
    return false;
  }
  const size_t len = f.size();
  if (len == 0 || len > kMaxUploadBytes) {
    f.close();
    err = "cached original is unusable";
    return false;
  }

#if defined(BOARD_HAS_PSRAM)
  uint8_t* buf = static_cast<uint8_t*>(ps_malloc(len));
  if (!buf) buf = static_cast<uint8_t*>(malloc(len));
#else
  uint8_t* buf = static_cast<uint8_t*>(malloc(len));
#endif
  if (!buf) {
    f.close();
    err = "not enough memory to re-process";
    return false;
  }
  const size_t got = f.read(buf, len);
  f.close();
  if (got != len) {
    free(buf);
    err = "cached original could not be read";
    return false;
  }

  DecodedImage img;
  const bool decoded = decodeImage(buf, len, img, err);
  free(buf);
  if (!decoded) return false;

  uint8_t frame[kArtBytes];
  const DerezOptions opts = s.derezOptions();
  const DerezAlgorithm* used =
      derezRun(img.view(), opts, s.derezAlgorithm, frame, kArtN);
  if (!used) {
    err = "derez failed";
    return false;
  }
  storeFrame(frame);

  Lock lock(mutex_);
  info_.hasOriginal = true;
  info_.originalBytes = len;
  info_.sourceWidth = img.sourceWidth();
  info_.sourceHeight = img.sourceHeight();
  copyStr(info_.algorithm, used->id);
  copyStr(info_.format, formatExtension(fmt));
  return true;
}

void ArtStore::clear() {
  if (LittleFS.exists(kJpegPath)) LittleFS.remove(kJpegPath);
  if (LittleFS.exists(kPngPath)) LittleFS.remove(kPngPath);

  Lock lock(mutex_);
  memset(frame_, 0, kArtBytes);
  info_ = ArtInfo();
}

}  // namespace album
