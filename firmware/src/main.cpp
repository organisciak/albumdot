#include <Arduino.h>
#include <LittleFS.h>

#include "app.h"
#include "web_ui.h"

// AlbumDot — 24x24 album art display on a Lolin S3 Mini.
//
// Render runs from loop() on the Arduino core; AsyncWebServer runs on its own
// AsyncTCP task, which is why ArtStore is mutex-guarded. When the audio
// milestone lands, FFT gets pinned to the other core and the render loop
// moves with it — the split DESIGN.md section 4 describes. Until then a
// single loop at 60 fps has enormous headroom: three parallel chains of 192
// LEDs clock out in about 5.8 ms.

namespace {
constexpr uint32_t kTargetFps = 60;
constexpr uint32_t kFramePeriodMs = 1000 / kTargetFps;

album::App g_app;
album::WebUI g_web;
uint32_t g_nextFrameMs = 0;
}  // namespace

void setup() {
  Serial.begin(115200);
  // Route the ESP log stream (log_i/log_e) to Serial. With CDC-on-boot,
  // Serial is the USB port but the log console is still UART0 — without
  // this call every log_* line goes to pins that connect to nothing.
  Serial.setDebugOutput(true);
  delay(200);  // let the USB CDC port enumerate before the first log line

  log_i("AlbumDot starting on %s", ALBUM_BOARD_NAME);

  // `true` formats on first boot rather than leaving the device with no
  // filesystem and no way to say so.
  if (!LittleFS.begin(true)) {
    log_e("LittleFS failed to mount; artwork caching and the web UI are down");
  }

  g_app.begin();
  g_web.begin(g_app);

  const album::Settings& s = g_app.settings();
  log_i("matrix %dx%d, %d LEDs across %d output(s)", g_app.map().width(),
        g_app.map().height(), g_app.map().ledCount(),
        g_app.map().outputCount());
  log_i("power budget %.0f mA (%.0f mA/LED full white, %.1f mA idle)",
        s.power.budgetMA, s.power.perLedFullWhiteMA, s.power.idlePerLedMA);
}

void loop() {
  g_app.loop();

  const uint32_t now = millis();
  if (static_cast<int32_t>(now - g_nextFrameMs) >= 0) {
    g_app.renderFrame();
    // Schedule from the deadline rather than from now, so a late frame does
    // not push every subsequent one late as well.
    g_nextFrameMs += kFramePeriodMs;
    if (static_cast<int32_t>(now - g_nextFrameMs) >= 0) {
      g_nextFrameMs = now + kFramePeriodMs;  // fell far behind; resynchronise
    }
  }

  // Yield so the AsyncTCP and WiFi tasks get their turn. Without this the
  // web UI becomes sluggish under a tight render loop.
  delay(1);
}
