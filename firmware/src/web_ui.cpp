#include "web_ui.h"

#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <Update.h>

#include <cstring>

#include "album_derez.h"
#include "album_power.h"
#include "album_testpattern.h"
#include "generated/web_index.h"

namespace album {

namespace {

AsyncWebServer g_server(80);
App* g_app = nullptr;

// --- request bodies --------------------------------------------------------
//
// AsyncWebServer delivers bodies in chunks, and everything here needs the
// whole thing before it can act: a JPEG cannot be decoded incrementally into
// a random-access buffer, a raw frame is meaningless until complete, and JSON
// does not parse in pieces.
//
// The order of callbacks is: onBody for each chunk, then onRequest once the
// request is fully parsed. So bodies accumulate in onBody and every response
// is sent from onRequest.
//
// The buffers are file-scope singletons rather than per-request state.
// AsyncWebServer runs all handlers on one AsyncTCP task, so requests do not
// interleave — but two clients uploading at once would still collide. That is
// an accepted limit for a single-user device; making it safe would mean
// per-request allocation of up to 256 KB.

struct PendingBody {
  uint8_t* data = nullptr;
  size_t len = 0;
  size_t cap = 0;
  bool tooLarge = false;
  bool outOfMemory = false;
  bool started = false;

  bool reserve(size_t total) {
    if (data && cap >= total) {
      len = 0;
      return true;
    }
    free(data);
#if defined(BOARD_HAS_PSRAM)
    data = static_cast<uint8_t*>(ps_malloc(total));
    if (!data) data = static_cast<uint8_t*>(malloc(total));
#else
    data = static_cast<uint8_t*>(malloc(total));
#endif
    cap = data ? total : 0;
    len = 0;
    return data != nullptr;
  }

  void release() {
    free(data);
    data = nullptr;
    cap = len = 0;
    started = false;
    tooLarge = outOfMemory = false;
  }
};

PendingBody g_artBody;
PendingBody g_jsonBody;

/** Accumulate one chunk. Errors are recorded and reported from onRequest. */
void collect(PendingBody& pb, uint8_t* data, size_t len, size_t index,
             size_t total, size_t maxBytes) {
  if (index == 0) {
    pb.started = true;
    pb.tooLarge = false;
    pb.outOfMemory = false;
    pb.len = 0;
    if (total == 0 || total > maxBytes) {
      pb.tooLarge = true;
      return;
    }
    if (!pb.reserve(total)) {
      pb.outOfMemory = true;
      return;
    }
  }
  if (pb.tooLarge || pb.outOfMemory || !pb.data) return;
  if (index + len > pb.cap) {
    pb.tooLarge = true;
    return;
  }
  memcpy(pb.data + index, data, len);
  pb.len = index + len;
}

void sendJsonError(AsyncWebServerRequest* req, int code, const String& msg) {
  JsonDocument doc;
  doc["ok"] = false;
  doc["error"] = msg;
  String out;
  serializeJson(doc, out);
  req->send(code, "application/json", out);
}

void sendJsonOk(AsyncWebServerRequest* req, const String& msg = "") {
  JsonDocument doc;
  doc["ok"] = true;
  if (msg.length()) doc["message"] = msg;
  String out;
  serializeJson(doc, out);
  req->send(200, "application/json", out);
}

/** Common precondition check for a body-carrying endpoint. Sends the error
 *  and returns false when the body never arrived or could not be held. */
bool bodyReady(AsyncWebServerRequest* req, PendingBody& pb, const char* what) {
  if (!pb.started || pb.len == 0) {
    sendJsonError(req, 400, String("expected ") + what);
    return false;
  }
  if (pb.tooLarge) {
    pb.release();
    sendJsonError(req, 413,
                  "body must be 1.." + String(kMaxUploadBytes) + " bytes");
    return false;
  }
  if (pb.outOfMemory) {
    pb.release();
    sendJsonError(req, 507, "not enough memory to receive the body");
    return false;
  }
  return true;
}

void buildState(JsonObject root) {
  App& app = *g_app;
  const Settings& s = app.settings();

  settingsToJson(s, root["settings"].to<JsonObject>(), /*includeSecrets=*/false);

  JsonObject disp = root["display"].to<JsonObject>();
  disp["width"] = app.map().width();
  disp["height"] = app.map().height();
  disp["ledCount"] = app.map().ledCount();
  disp["mapValid"] = app.map().valid();
  disp["mapError"] = app.map().error();
  disp["maxParallelOutputs"] = LedOutput::maxParallelOutputs();
  // Outputs the driver actually created; if this is ever less than the map's
  // output count, bus creation failed and the map alone would hide it.
  disp["driverOutputs"] = app.driverOutputCount();
  JsonArray outs = disp["outputs"].to<JsonArray>();
  for (int o = 0; o < app.map().outputCount(); o++) {
    JsonObject e = outs.add<JsonObject>();
    e["gpio"] = s.panels.outputs[o].gpio;
    e["start"] = app.map().outputStart(o);
    e["length"] = app.map().outputLength(o);
  }

  JsonObject st = root["stats"].to<JsonObject>();
  st["fps"] = app.fps();
  st["estimateMA"] = app.stats().estimateMA;
  st["powerScale"] = app.stats().powerScale;
  st["limited"] = app.stats().limited;
  st["freeHeap"] = ESP.getFreeHeap();
  st["freePsram"] = ESP.getFreePsram();
  st["uptimeS"] = millis() / 1000;

  // The numbers that explain why a small budget looks dim, rather than
  // leaving it to be discovered by squinting.
  const PowerHeadroom h = headroom(app.map().ledCount(), s.power);
  JsonObject hd = root["headroom"].to<JsonObject>();
  hd["fixedMA"] = h.fixedMA;
  hd["availableMA"] = h.availableMA;
  hd["fullWhiteMA"] = h.fullWhiteMA;
  hd["maxWhiteFraction"] = h.maxWhiteFraction;

  JsonObject net = root["net"].to<JsonObject>();
  net["state"] = app.net().stateName();
  net["ip"] = app.net().ip();
  net["hostname"] = app.net().hostname();
  net["mdns"] = app.net().hostname() + ".local";
  net["rssi"] = app.net().rssi();
  net["lastDisconnect"] = app.net().lastDisconnectReason();

  const ArtInfo info = app.art().info();
  JsonObject art = root["art"].to<JsonObject>();
  art["hasArt"] = info.hasArt;
  art["hasOriginal"] = info.hasOriginal;
  art["sourceWidth"] = info.sourceWidth;
  art["sourceHeight"] = info.sourceHeight;
  art["originalBytes"] = info.originalBytes;
  // String() forces a copy. ArduinoJson stores const char* BY POINTER, and
  // `info` is a stack local that is gone by the time the document is
  // serialised — without the copy these fields dangle into dead stack.
  art["algorithm"] = String(info.algorithm);
  art["format"] = String(info.format);

  // Catalogues, so the UI never hard-codes a list the firmware owns: a new
  // derez algorithm appears in the picker with no page change.
  int algoCount = 0;
  const DerezAlgorithm* algos = derezAlgorithms(algoCount);
  JsonArray aj = root["algorithms"].to<JsonArray>();
  for (int i = 0; i < algoCount; i++) {
    JsonObject e = aj.add<JsonObject>();
    e["id"] = algos[i].id;
    e["label"] = algos[i].label;
    e["desc"] = algos[i].desc;
  }

  int patCount = 0;
  const TestPatternInfo* pats = testPatterns(patCount);
  JsonArray pj = root["testPatterns"].to<JsonArray>();
  for (int i = 0; i < patCount; i++) {
    JsonObject e = pj.add<JsonObject>();
    e["id"] = pats[i].id;
    e["label"] = pats[i].label;
    e["desc"] = pats[i].desc;
  }
  root["testPattern"] = testPatternId(app.testPattern());
  root["board"] = ALBUM_BOARD_NAME;
}

}  // namespace

void WebUI::begin(App& app) {
  app_ = &app;
  g_app = &app;

  // --- state -------------------------------------------------------------
  g_server.on("/api/state", HTTP_GET, [](AsyncWebServerRequest* req) {
    JsonDocument doc;
    buildState(doc.to<JsonObject>());
    String out;
    serializeJson(doc, out);
    req->send(200, "application/json", out);
  });

  // --- settings (partial JSON patch) -------------------------------------
  g_server.on(
      "/api/settings", HTTP_POST,
      [](AsyncWebServerRequest* req) {
        if (!bodyReady(req, g_jsonBody, "a JSON body")) return;

        JsonDocument doc;
        const DeserializationError jsonErr =
            deserializeJson(doc, g_jsonBody.data, g_jsonBody.len);
        g_jsonBody.release();
        if (jsonErr) {
          sendJsonError(req, 400, String("bad JSON: ") + jsonErr.c_str());
          return;
        }

        Settings next = g_app->settings();
        settingsFromJson(next, doc.as<JsonObjectConst>());

        String applyErr;
        const bool ok = g_app->applySettings(next, applyErr);

        // Reply with the full new state so the page never has to guess what
        // the device made of a partial patch.
        JsonDocument out;
        JsonObject root = out.to<JsonObject>();
        root["ok"] = ok;
        if (applyErr.length()) root["error"] = applyErr;
        buildState(root);
        String body;
        serializeJson(out, body);
        req->send(ok ? 200 : 500, "application/json", body);
      },
      nullptr,
      [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index,
         size_t total) {
        collect(g_jsonBody, data, len, index, total, 16 * 1024);
      });

  // --- art -----------------------------------------------------------------
  // ORDER MATTERS: AsyncWebServer dispatches to the first handler whose URI
  // matches, and its matching treats a registered URI as a path prefix — a
  // handler on /api/art also claims /api/art/raw. The more specific routes
  // must therefore be registered first.
  // --- art: raw 24x24 RGB888 ---------------------------------------------
  g_server.on(
      "/api/art/raw", HTTP_POST,
      [](AsyncWebServerRequest* req) {
        if (!bodyReady(req, g_artBody, "a pixel body")) return;

        String err;
        const bool ok = g_app->art().setRaw(g_artBody.data, g_artBody.len,
                                            g_app->settings(), err);
        g_artBody.release();
        if (!ok) {
          sendJsonError(req, 400, err);
          return;
        }
        g_app->setTestPattern(TestPattern::None);
        sendJsonOk(req);
      },
      nullptr,
      [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index,
         size_t total) {
        collect(g_artBody, data, len, index, total, kMaxUploadBytes);
      });

  // --- art: re-derez the cached original ---------------------------------
  g_server.on("/api/art/reprocess", HTTP_POST,
              [](AsyncWebServerRequest* req) {
                String err;
                if (!g_app->reprocessArt(err)) {
                  sendJsonError(req, 409, err);
                  return;
                }
                g_app->setTestPattern(TestPattern::None);
                sendJsonOk(req);
              });

  // --- art: encoded JPEG or PNG ------------------------------------------
  g_server.on(
      "/api/art", HTTP_POST,
      [](AsyncWebServerRequest* req) {
        if (!bodyReady(req, g_artBody, "an image body")) return;

        String err;
        const bool ok = g_app->art().setEncoded(g_artBody.data, g_artBody.len,
                                                g_app->settings(), err);
        g_artBody.release();
        if (!ok) {
          sendJsonError(req, 400, err);
          return;
        }
        // Showing art means the user wants art, not whatever test pattern
        // may still be running.
        g_app->setTestPattern(TestPattern::None);
        sendJsonOk(req, err);  // err may carry a non-fatal caveat
      },
      nullptr,
      [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index,
         size_t total) {
        collect(g_artBody, data, len, index, total, kMaxUploadBytes);
      });

  g_server.on("/api/art", HTTP_DELETE, [](AsyncWebServerRequest* req) {
    g_app->art().clear();
    sendJsonOk(req);
  });

  // --- preview: the real framebuffer, so it cannot lie -------------------
  g_server.on("/api/preview", HTTP_GET, [](AsyncWebServerRequest* req) {
    uint8_t frame[kArtBytes];
    g_app->copyDisplayedImage(frame);
    // A response stream copies the bytes into its own buffer. The pointer
    // overloads of beginResponse do not, and this buffer is on the stack.
    AsyncResponseStream* res =
        req->beginResponseStream("application/octet-stream", kArtBytes);
    res->write(frame, kArtBytes);
    res->addHeader("Cache-Control", "no-store");
    req->send(res);
  });

  // --- test patterns -----------------------------------------------------
  g_server.on("/api/test", HTTP_POST, [](AsyncWebServerRequest* req) {
    if (!req->hasParam("pattern")) {
      sendJsonError(req, 400, "missing 'pattern'");
      return;
    }
    const String id = req->getParam("pattern")->value();
    g_app->setTestPattern(testPatternFromId(id.c_str()));
    sendJsonOk(req, "showing " + String(testPatternId(g_app->testPattern())));
  });

  // --- firmware update (OTA) ---------------------------------------------
  // Raw .bin body, same style as the art endpoints:
  //   curl -X POST --data-binary @firmware.bin http://album.local/api/update
  // This endpoint is what keeps the device off the USB cable: without it the
  // first flash over WLED's OTA would strand it there.
  g_server.on(
      "/api/update", HTTP_POST,
      [](AsyncWebServerRequest* req) {
        const bool ok = !Update.hasError();
        g_app->setUpdating(false);
        if (!ok) {
          sendJsonError(req, 500,
                        String("update failed: ") + Update.errorString());
          return;
        }
        sendJsonOk(req, "flashed; rebooting");
        g_app->requestReboot();
      },
      nullptr,
      [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index,
         size_t total) {
        if (index == 0) {
          // A previous upload that died mid-transfer (timeout, closed tab)
          // leaves Update running with its write cursor mid-partition. If
          // that zombie session isn't aborted, begin() fails and the writes
          // below APPEND this upload to the last one's bytes — producing a
          // spliced image that fails verification. Found the hard way.
          if (Update.isRunning()) {
            log_w("aborting stale OTA session");
            Update.abort();
          }
          // Pause rendering: interleaving flash-cache suspends with LED DMA
          // is asking for glitches at best.
          g_app->setUpdating(true);
          if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
            log_e("OTA begin failed: %s", Update.errorString());
            return;
          }
          log_i("OTA started: %u bytes", total);
        }
        if (Update.isRunning()) {
          if (Update.write(data, len) != len) {
            log_e("OTA write failed: %s", Update.errorString());
            Update.abort();
          } else if (index + len >= total) {
            if (!Update.end(true)) {
              log_e("OTA end failed: %s", Update.errorString());
            }
          }
        }
      });

  // --- hardware diagnostics ----------------------------------------------
  // Drives ONE pixel through the RMT peripheral — a different silicon block
  // from the LCD_CAM driver the firmware normally uses. Exists to split
  // "LED driver bug" from "signal never leaves the board": same pin, same
  // wiring, independent transmit hardware. Pauses rendering so the LCD
  // driver cannot reclaim the pin mid-test; reboot (or /api/reboot) restores
  // normal output fully.
  g_server.on("/api/diag/pixel", HTTP_POST, [](AsyncWebServerRequest* req) {
    if (!req->hasParam("pin")) {
      sendJsonError(req, 400, "missing 'pin'");
      return;
    }
    const int pin = req->getParam("pin")->value().toInt();
    if (pin < 0 || pin > 48) {
      sendJsonError(req, 400, "pin out of range");
      return;
    }
    auto param = [&](const char* name, int dflt) {
      return req->hasParam(name) ? req->getParam(name)->value().toInt() : dflt;
    };
    const uint8_t r = constrain(param("r", 180), 0, 255);
    const uint8_t g = constrain(param("g", 0), 0, 255);
    const uint8_t b = constrain(param("b", 0), 0, 255);
    g_app->setUpdating(true);  // park the LCD driver
    rgbLedWrite(static_cast<uint8_t>(pin), r, g, b);
    sendJsonOk(req, "one pixel via RMT on GPIO " + String(pin) +
                        " — first LED of that chain should show it; reboot to "
                        "restore normal output");
  });

  // --- housekeeping ------------------------------------------------------
  g_server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest* req) {
    // The reboot itself is deferred to the main loop so this response can
    // flush first — send() only queues it.
    sendJsonOk(req, "rebooting");
    g_app->requestReboot();
  });

  // --- UI ----------------------------------------------------------------
  // The page is embedded in the firmware image (gzipped, generated by
  // scripts/embed_web.py). A LittleFS /index.html overrides it — that is the
  // development loop for iterating on the page without a firmware build.
  auto sendIndex = [](AsyncWebServerRequest* req) {
    if (LittleFS.exists("/index.html")) {
      req->send(LittleFS, "/index.html", "text/html");
      return;
    }
    AsyncWebServerResponse* res = req->beginResponse(
        200, "text/html", WEB_INDEX_GZ, WEB_INDEX_GZ_LEN);
    res->addHeader("Content-Encoding", "gzip");
    req->send(res);
  };
  g_server.on("/", HTTP_GET, sendIndex);

  // Any other file that happens to exist on LittleFS is served as-is.
  g_server.serveStatic("/", LittleFS, "/");

  g_server.onNotFound([sendIndex](AsyncWebServerRequest* req) {
    if (req->url().startsWith("/api/")) {
      sendJsonError(req, 404, "no such endpoint");
      return;
    }
    // Single-page UI: unknown paths get the page, not a dead-server 404.
    sendIndex(req);
  });

  g_server.begin();
  log_i("web server up");
}

}  // namespace album
