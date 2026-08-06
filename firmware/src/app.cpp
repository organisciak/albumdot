#include "app.h"

#include <LittleFS.h>

#include <cstring>

namespace album {

namespace {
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

bool App::begin() {
  mutex_ = xSemaphoreCreateMutex();

  settings_ = store_.load();
  sanitize(settings_);

  if (!art_.begin()) {
    log_e("art store failed to start");
  }

  String err;
  if (!rebuildOutputs(err)) {
    // Keep going: a device that boots with no LEDs but a working web UI can
    // be fixed from the web UI. One that refuses to boot cannot.
    log_e("LED outputs did not start: %s", err.c_str());
  }

  net_.begin(settings_);
  lastFpsMs_ = millis();
  return true;
}

bool App::rebuildOutputs(String& err) {
  if (!map_.build(settings_.panels)) {
    err = String("panel map invalid: ") + map_.error();
    return false;
  }
  renderer_.configure(settings_, map_);
  if (!leds_.begin(settings_.panels, map_)) {
    err = "LED output could not start (check pins and RMT channels)";
    return false;
  }
  return true;
}

bool App::applySettings(const Settings& next, String& err) {
  Settings candidate = next;
  sanitize(candidate);

  const Settings before = settings_;
  const bool outputs = needsOutputRestart(before, candidate);
  const bool network = needsNetworkRestart(before, candidate);
  // A change to any of these alters what the pixels should look like, so the
  // artwork has to be pushed through the pipeline again rather than left as
  // it was rendered under the old ones.
  const bool rederez =
      strcmp(before.derezAlgorithm, candidate.derezAlgorithm) != 0 ||
      before.cropMode != candidate.cropMode ||
      memcmp(&before.manualCrop, &candidate.manualCrop, sizeof(CropRect)) != 0 ||
      before.post.saturation != candidate.post.saturation ||
      before.post.blackFloor != candidate.post.blackFloor;

  bool ok = true;
  {
    // The render loop must not be mid-frame while the map, renderer or LED
    // buses are rebuilt under it.
    Lock lock(mutex_);
    settings_ = candidate;
    if (outputs) {
      String e;
      if (!rebuildOutputs(e)) {
        err = e;
        ok = false;
      }
    } else {
      // Gamma, brightness, colour order and power all live in the renderer
      // and need no teardown.
      renderer_.configure(settings_, map_);
    }
  }

  if (rederez && art_.info().hasOriginal) {
    String e;
    if (!art_.reprocess(settings_, e)) {
      // Not fatal: the previous frame stays up. Only surface it if nothing
      // more serious already failed.
      if (ok) err = e;
      log_w("re-derez after settings change failed: %s", e.c_str());
    }
  }

  if (!store_.save(settings_)) {
    if (ok) err = "settings applied but could not be saved";
    ok = false;
  }

  // Deferred: reconnecting here would cut the very TCP connection carrying
  // this request's response. loop() fires it once the reply is out.
  if (network) netRestartAtMs_ = millis() + 750;
  return ok;
}

void App::loop() {
  net_.loop();

  const uint32_t now = millis();
  if (netRestartAtMs_ && static_cast<int32_t>(now - netRestartAtMs_) >= 0) {
    netRestartAtMs_ = 0;
    log_i("applying deferred network restart");
    net_.restart(settings_);
  }
  if (rebootAtMs_ && static_cast<int32_t>(now - rebootAtMs_) >= 0) {
    log_i("rebooting");
    delay(50);
    ESP.restart();
  }
}

void App::copyDisplayedImage(uint8_t* dst) const {
  Lock lock(mutex_);
  if (testPattern_ != TestPattern::None) {
    renderTestPattern(testPattern_, map_, frameCounter_, dst, kArtN, kArtN);
  } else {
    art_.copyFrame(dst);
  }
}

bool App::renderFrame() {
  if (updating_) return false;  // don't fight OTA flash writes for the bus
  if (!leds_.ready()) return false;

  Lock lock(mutex_);

  if (testPattern_ != TestPattern::None) {
    renderTestPattern(testPattern_, map_, frameCounter_, image_, kArtN, kArtN);
  } else {
    art_.copyFrame(image_);
  }

  stats_ = renderer_.render(image_, wire_);
  leds_.show(wire_, stats_.ledCount);

  frameCounter_++;
  framesSinceFps_++;
  const uint32_t now = millis();
  if (now - lastFpsMs_ >= 1000) {
    fps_ = framesSinceFps_ * 1000.0f / (now - lastFpsMs_);
    framesSinceFps_ = 0;
    lastFpsMs_ = now;
  }
  return true;
}

}  // namespace album
