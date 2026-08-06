#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "album_geometry.h"
#include "album_settings.h"
#include "decode.h"

// The current artwork: a 24x24 RGB framebuffer, plus the original file kept
// on LittleFS so a change of derez algorithm re-processes without a
// re-upload (docs/DESIGN.md section 5).
//
// THREADING
//
// Uploads arrive on the AsyncTCP task and the framebuffer is read by the
// render loop on the main task, so this is genuinely concurrent. Access is
// guarded by a mutex rather than a lock-free swap: the render loop holds it
// only long enough to memcpy 1728 bytes, which is a few microseconds, and a
// mutex is far easier to reason about than a torn-frame window.

namespace album {

/** Largest upload accepted. The LittleFS partition is 512 KB and the web UI
 *  needs a corner of it. Album art JPEGs run 50-200 KB, so this is generous;
 *  the ceiling exists to keep a runaway upload from filling the filesystem. */
constexpr size_t kMaxUploadBytes = 256 * 1024;

constexpr int kArtN = kMatrixW;  // 24 — the framebuffer is square
constexpr size_t kArtBytes = static_cast<size_t>(kArtN) * kArtN * 3;

struct ArtInfo {
  bool hasArt = false;
  bool hasOriginal = false;  // false for raw pixel pushes, which cannot re-derez
  int sourceWidth = 0;
  int sourceHeight = 0;
  size_t originalBytes = 0;
  char algorithm[24] = "";
  char format[8] = "";
};

class ArtStore {
 public:
  bool begin();

  /**
   * Decode an uploaded JPEG/PNG, derez it, and cache the original.
   * `err` carries a user-facing reason on failure.
   */
  bool setEncoded(const uint8_t* data, size_t len, const Settings& s, String& err);

  /**
   * Accept already-correctly-sized pixels: 24*24*3 bytes of RGB888, row-major
   * from the top. Skips decode and downscale entirely — the path for a sender
   * that has done its own processing. Colour post still applies, so the
   * result matches what the same pixels would look like arriving as an image.
   */
  bool setRaw(const uint8_t* rgb, size_t len, const Settings& s, String& err);

  /**
   * Re-run the derez pipeline over the cached original with current settings.
   * This is what makes the algorithm picker live. Returns false with a reason
   * if there is no cached original — a raw push leaves nothing to re-process.
   */
  bool reprocess(const Settings& s, String& err);

  /** Clear the artwork and forget the cached original. */
  void clear();

  /** Copy the framebuffer out. `dst` must hold kArtBytes. */
  void copyFrame(uint8_t* dst) const;

  ArtInfo info() const;

 private:
  bool storeFrame(const uint8_t* rgb24);
  bool writeOriginal(const uint8_t* data, size_t len, ImageFormat fmt);
  static const char* pathFor(ImageFormat fmt);

  mutable SemaphoreHandle_t mutex_ = nullptr;
  uint8_t frame_[kArtBytes] = {0};
  ArtInfo info_;
};

}  // namespace album
