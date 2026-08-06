#include "config.h"

#include <Preferences.h>

#include <cstring>

namespace album {

namespace {

constexpr const char* kNamespace = "albumdot";
constexpr const char* kKey = "settings";

template <int N>
void copyStr(char (&dst)[N], const char* src) {
  if (!src) return;
  strncpy(dst, src, N - 1);
  dst[N - 1] = '\0';
}

const char* cropModeName(CropMode m) {
  switch (m) {
    case CropMode::Fit: return "fit";
    case CropMode::Manual: return "manual";
    case CropMode::Auto: return "auto";
    case CropMode::Fill:
    default: return "fill";
  }
}

CropMode cropModeFromName(const char* s, CropMode fallback) {
  if (!s) return fallback;
  if (!strcmp(s, "fill")) return CropMode::Fill;
  if (!strcmp(s, "fit")) return CropMode::Fit;
  if (!strcmp(s, "manual")) return CropMode::Manual;
  if (!strcmp(s, "auto")) return CropMode::Auto;
  return fallback;
}

}  // namespace

void settingsToJson(const Settings& s, JsonObject doc, bool includeSecrets) {
  doc["hostname"] = s.hostname;

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["ssid"] = s.ssid;
  wifi["hasPassword"] = s.psk[0] != '\0';
  if (includeSecrets) wifi["psk"] = s.psk;

  JsonObject d = doc["display"].to<JsonObject>();
  d["colorOrder"] = s.colorOrder;
  d["brightness"] = s.brightness;
  d["gamma"] = s.post.gamma;
  d["saturation"] = s.post.saturation;
  d["blackFloor"] = s.post.blackFloor;

  JsonObject p = doc["power"].to<JsonObject>();
  p["budgetMA"] = s.power.budgetMA;
  p["perLedMA"] = s.power.perLedFullWhiteMA;
  p["idleLedMA"] = s.power.idlePerLedMA;
  p["controllerMA"] = s.power.controllerMA;

  JsonObject a = doc["art"].to<JsonObject>();
  a["algorithm"] = s.derezAlgorithm;
  a["cropMode"] = cropModeName(s.cropMode);
  JsonObject crop = a["crop"].to<JsonObject>();
  crop["x"] = s.manualCrop.x;
  crop["y"] = s.manualCrop.y;
  crop["w"] = s.manualCrop.w;
  crop["h"] = s.manualCrop.h;

  JsonObject panels = doc["panels"].to<JsonObject>();
  panels["panelsX"] = s.panels.panelsX;
  panels["panelsY"] = s.panels.panelsY;
  JsonObject layout = panels["layout"].to<JsonObject>();
  layout["serpentine"] = s.panels.layout.serpentine;
  layout["vertical"] = s.panels.layout.vertical;
  layout["flipX"] = s.panels.layout.flipX;
  layout["flipY"] = s.panels.layout.flipY;

  JsonArray outs = panels["outputs"].to<JsonArray>();
  for (int o = 0; o < s.panels.outputCount; o++) {
    JsonObject out = outs.add<JsonObject>();
    out["gpio"] = s.panels.outputs[o].gpio;
    JsonArray list = out["panels"].to<JsonArray>();
    for (int i = 0; i < s.panels.outputs[o].panelCount; i++) {
      list.add(s.panels.outputs[o].panels[i]);
    }
  }
}

bool settingsFromJson(Settings& s, JsonObjectConst doc) {
  const Settings before = s;

  if (doc["hostname"].is<const char*>()) copyStr(s.hostname, doc["hostname"]);

  JsonObjectConst wifi = doc["wifi"];
  if (!wifi.isNull()) {
    if (wifi["ssid"].is<const char*>()) copyStr(s.ssid, wifi["ssid"]);
    // An absent psk means "leave it alone", which is what lets the UI submit
    // the WiFi form without having to know the current password. An empty
    // string is a deliberate clear.
    if (wifi["psk"].is<const char*>()) copyStr(s.psk, wifi["psk"]);
  }

  JsonObjectConst d = doc["display"];
  if (!d.isNull()) {
    if (d["colorOrder"].is<const char*>()) copyStr(s.colorOrder, d["colorOrder"]);
    if (d["brightness"].is<float>()) s.brightness = d["brightness"];
    if (d["gamma"].is<float>()) s.post.gamma = d["gamma"];
    if (d["saturation"].is<float>()) s.post.saturation = d["saturation"];
    if (d["blackFloor"].is<int>()) {
      const int v = d["blackFloor"];
      s.post.blackFloor = static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
  }

  JsonObjectConst p = doc["power"];
  if (!p.isNull()) {
    if (p["budgetMA"].is<float>()) s.power.budgetMA = p["budgetMA"];
    if (p["perLedMA"].is<float>()) s.power.perLedFullWhiteMA = p["perLedMA"];
    if (p["idleLedMA"].is<float>()) s.power.idlePerLedMA = p["idleLedMA"];
    if (p["controllerMA"].is<float>()) s.power.controllerMA = p["controllerMA"];
  }

  JsonObjectConst a = doc["art"];
  if (!a.isNull()) {
    if (a["algorithm"].is<const char*>()) copyStr(s.derezAlgorithm, a["algorithm"]);
    if (a["cropMode"].is<const char*>()) {
      s.cropMode = cropModeFromName(a["cropMode"], s.cropMode);
    }
    JsonObjectConst crop = a["crop"];
    if (!crop.isNull()) {
      if (crop["x"].is<int>()) s.manualCrop.x = crop["x"];
      if (crop["y"].is<int>()) s.manualCrop.y = crop["y"];
      if (crop["w"].is<int>()) s.manualCrop.w = crop["w"];
      if (crop["h"].is<int>()) s.manualCrop.h = crop["h"];
    }
  }

  JsonObjectConst panels = doc["panels"];
  if (!panels.isNull()) {
    JsonObjectConst layout = panels["layout"];
    if (!layout.isNull()) {
      if (layout["serpentine"].is<bool>()) s.panels.layout.serpentine = layout["serpentine"];
      if (layout["vertical"].is<bool>()) s.panels.layout.vertical = layout["vertical"];
      if (layout["flipX"].is<bool>()) s.panels.layout.flipX = layout["flipX"];
      if (layout["flipY"].is<bool>()) s.panels.layout.flipY = layout["flipY"];
    }

    JsonArrayConst outs = panels["outputs"];
    if (!outs.isNull()) {
      // Build into a scratch copy so a malformed list cannot leave the live
      // map half-rewritten; sanitize() reverts to defaults if it will not
      // compile.
      PanelMap next = s.panels;
      next.outputCount = 0;
      for (JsonObjectConst out : outs) {
        if (next.outputCount >= kMaxOutputs) break;
        OutputConfig& oc = next.outputs[next.outputCount];
        oc = OutputConfig();
        oc.gpio = out["gpio"].is<int>() ? static_cast<int8_t>(out["gpio"]) : -1;
        JsonArrayConst list = out["panels"];
        oc.panelCount = 0;
        for (JsonVariantConst v : list) {
          if (oc.panelCount >= kMaxPanels) break;
          oc.panels[oc.panelCount++] = static_cast<uint8_t>(v.as<int>());
        }
        next.outputCount++;
      }
      if (next.outputCount > 0) s.panels = next;
    }
  }

  sanitize(s);
  return memcmp(&before, &s, sizeof(Settings)) != 0;
}

bool needsOutputRestart(const Settings& before, const Settings& after) {
  return memcmp(&before.panels, &after.panels, sizeof(PanelMap)) != 0;
}

bool needsNetworkRestart(const Settings& before, const Settings& after) {
  return strcmp(before.ssid, after.ssid) != 0 ||
         strcmp(before.psk, after.psk) != 0 ||
         strcmp(before.hostname, after.hostname) != 0;
}

Settings SettingsStore::load() {
  Settings s = defaultSettings();

  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) {
    log_i("no stored settings; using board defaults");
    return s;
  }
  String json = prefs.getString(kKey, "");
  prefs.end();

  if (json.length() == 0) {
    log_i("no stored settings; using board defaults");
    return s;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, json);
  if (err) {
    // Defaults beat a dead device. The bad record is left in place rather
    // than deleted, so it can still be read back over serial if the cause
    // matters later.
    log_e("stored settings unreadable (%s); using defaults", err.c_str());
    return s;
  }

  settingsFromJson(s, doc.as<JsonObjectConst>());
  return s;
}

bool SettingsStore::save(const Settings& s) {
  JsonDocument doc;
  JsonObject root = doc.to<JsonObject>();
  settingsToJson(s, root, /*includeSecrets=*/true);

  String json;
  serializeJson(doc, json);

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    log_e("could not open NVS for writing");
    return false;
  }
  const size_t written = prefs.putString(kKey, json);
  prefs.end();

  if (written == 0) {
    log_e("NVS write failed (%u bytes)", json.length());
    return false;
  }
  return true;
}

void SettingsStore::clear() {
  Preferences prefs;
  if (prefs.begin(kNamespace, false)) {
    prefs.clear();
    prefs.end();
  }
}

}  // namespace album
