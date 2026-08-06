#include "net.h"

#include <ESPmDNS.h>
#include <WiFi.h>

namespace album {

namespace {
#ifndef ALBUM_AP_SSID
#define ALBUM_AP_SSID "albumdot-setup"
#endif

// Retry backoff. WiFi that is merely out of range should not spin the radio
// at full rate forever, but a router that rebooted should be picked up
// within a reasonable time.
constexpr uint32_t kRetryMs = 15000;
constexpr uint32_t kConnectTimeoutMs = 20000;
// After this many failed attempts, fall back to the AP so the device stays
// configurable rather than retrying credentials that are simply wrong.
constexpr uint32_t kAttemptsBeforeAp = 3;
}  // namespace

void Net::begin(const Settings& s) {
  hostname_ = s.hostname;
  ssid_ = s.ssid;
  psk_ = s.psk;
  attempts_ = 0;
  mdnsUp_ = false;

  WiFi.persistent(false);
  WiFi.setHostname(hostname_.c_str());
  // Sleep costs responsiveness on the web UI for power savings this device,
  // wired to a wall supply, has no use for.
  WiFi.setSleep(false);

  if (ssid_.length() == 0) {
    startAccessPoint();
    return;
  }
  startStation();
}

void Net::restart(const Settings& s) {
  MDNS.end();
  mdnsUp_ = false;
  WiFi.disconnect(true);
  WiFi.softAPdisconnect(true);
  begin(s);
}

void Net::startStation() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(hostname_.c_str());
  WiFi.begin(ssid_.c_str(), psk_.c_str());
  state_ = NetState::Connecting;
  lastAttemptMs_ = millis();
  attempts_++;
  log_i("connecting to '%s' (attempt %u)", ssid_.c_str(), attempts_);
}

void Net::startAccessPoint() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ALBUM_AP_SSID);
  state_ = NetState::AccessPoint;
  log_i("access point '%s' up at %s", ALBUM_AP_SSID,
        WiFi.softAPIP().toString().c_str());
  startMdns();
}

void Net::startMdns() {
  if (mdnsUp_) MDNS.end();
  if (!MDNS.begin(hostname_.c_str())) {
    log_e("mDNS failed to start");
    mdnsUp_ = false;
    return;
  }
  MDNS.addService("http", "tcp", 80);
  mdnsUp_ = true;
  log_i("reachable at http://%s.local", hostname_.c_str());
}

void Net::loop() {
  switch (state_) {
    case NetState::Connecting:
      if (WiFi.status() == WL_CONNECTED) {
        state_ = NetState::Connected;
        attempts_ = 0;
        log_i("connected: %s (rssi %d)", WiFi.localIP().toString().c_str(),
              WiFi.RSSI());
        startMdns();
      } else if (millis() - lastAttemptMs_ > kConnectTimeoutMs) {
        if (attempts_ >= kAttemptsBeforeAp) {
          log_w("giving up on '%s'; falling back to the setup AP",
                ssid_.c_str());
          startAccessPoint();
        } else {
          WiFi.disconnect();
          startStation();
        }
      }
      break;

    case NetState::Connected:
      if (WiFi.status() != WL_CONNECTED) {
        log_w("connection lost; reconnecting");
        MDNS.end();
        mdnsUp_ = false;
        startStation();
      }
      break;

    case NetState::AccessPoint:
      // If credentials exist, keep trying the real network in the background
      // so a router that comes back does not need a manual reboot.
      if (ssid_.length() > 0 && millis() - lastAttemptMs_ > kRetryMs) {
        attempts_ = 0;
        MDNS.end();
        mdnsUp_ = false;
        WiFi.softAPdisconnect(true);
        startStation();
      }
      break;

    case NetState::Idle:
      break;
  }
}

const char* Net::stateName() const {
  switch (state_) {
    case NetState::Connecting: return "connecting";
    case NetState::Connected: return "connected";
    case NetState::AccessPoint: return "access-point";
    case NetState::Idle:
    default: return "idle";
  }
}

String Net::ip() const {
  if (state_ == NetState::AccessPoint) return WiFi.softAPIP().toString();
  if (state_ == NetState::Connected) return WiFi.localIP().toString();
  return "";
}

int Net::rssi() const {
  return state_ == NetState::Connected ? WiFi.RSSI() : 0;
}

}  // namespace album
