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
constexpr uint32_t kRetryMs = 45000;
constexpr uint32_t kConnectTimeoutMs = 20000;
// While the AP fallback is serving, the station gets a bounded probe window
// and is then silenced until the next one. See startAccessPoint() for why
// leaving it retrying continuously makes the AP unusable.
constexpr uint32_t kApProbeWindowMs = 12000;
// After this many failed attempts, fall back to the AP so the device stays
// configurable rather than retrying credentials that are simply wrong.
constexpr uint32_t kAttemptsBeforeAp = 3;

/**
 * Reduced TX power, applied to both STA and AP.
 *
 * Diagnostic for the 2026-08-12 bring-up: RX was perfect (27 networks at
 * -50 dBm) while auth frames went unanswered by two different routers AND
 * the softAP was invisible to every scanner — the signature of a transmit
 * path that isn't radiating. Two mechanisms respond to lower TX power:
 * supply sag during full-power bursts (~350 mA spikes), and power reflected
 * off a detuned antenna. 8.5 dBm is the widely used "make flaky boards work"
 * setting. If this fixes it, make TX power a proper runtime setting; if not,
 * the antenna/matching hardware is condemned by elimination.
 */
constexpr wifi_power_t kTxPower = WIFI_POWER_8_5dBm;

void applyTxPower(const char* who) {
  const bool ok = WiFi.setTxPower(kTxPower);
  log_i("%s: TX power set to %d (ok=%d, readback %d)", who,
        static_cast<int>(kTxPower), ok, static_cast<int>(WiFi.getTxPower()));
}
}  // namespace

namespace {
/**
 * Log every visible network with its signal and security mode.
 *
 * Exists because "auth failed" has several very different causes that look
 * identical from the outside: wrong password, signal too weak to complete
 * the handshake, or a security mode the ESP32 cannot negotiate. A scan
 * distinguishes them in one shot — and it doubles as proof that the radio's
 * receive path works, which a failing station connection otherwise leaves in
 * doubt.
 */
void logScan() {
  // A scan cannot run while a connection attempt is in flight — scanNetworks()
  // returns WIFI_SCAN_FAILED instantly rather than blocking. That returns the
  // same "0 networks" a dead antenna would, so the in-flight attempt must be
  // stopped first or the diagnostic lies in exactly the situation it exists
  // for. (Tell the two apart by duration: a real scan takes seconds.)
  // A disconnect alone is not enough — after repeated failed joins the STA
  // state machine sits in a state the driver will not scan from (it also
  // logs ESP_ERR_WIFI_STATE on clear-config). Cycling the radio off and back
  // to a clean STA mode is what actually frees it.
  WiFi.scanDelete();
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  delay(200);
  WiFi.mode(WIFI_STA);
  delay(200);

  log_i("scanning for networks...");
  const uint32_t t0 = millis();
  const int n = WiFi.scanNetworks(/*async=*/false, /*show_hidden=*/true);
  const uint32_t took = millis() - t0;

  if (n < 0) {
    log_w("scan did not run (code %d after %u ms) — this says nothing about "
          "the radio, only that the driver refused the request",
          n, took);
    return;
  }
  if (n == 0) {
    log_w("scan completed in %u ms and found NO networks — now the antenna or "
          "RF section is a fair suspect",
          took);
    return;
  }
  log_i("scan completed in %u ms", took);
  log_i("%d networks visible:", n);
  for (int i = 0; i < n; i++) {
    const char* auth = "?";
    switch (WiFi.encryptionType(i)) {
      case WIFI_AUTH_OPEN: auth = "open"; break;
      case WIFI_AUTH_WEP: auth = "WEP"; break;
      case WIFI_AUTH_WPA_PSK: auth = "WPA"; break;
      case WIFI_AUTH_WPA2_PSK: auth = "WPA2"; break;
      case WIFI_AUTH_WPA_WPA2_PSK: auth = "WPA/WPA2"; break;
      case WIFI_AUTH_WPA2_ENTERPRISE: auth = "WPA2-ENTERPRISE"; break;
      case WIFI_AUTH_WPA3_PSK: auth = "WPA3"; break;
      case WIFI_AUTH_WPA2_WPA3_PSK: auth = "WPA2/WPA3"; break;
      case WIFI_AUTH_WAPI_PSK: auth = "WAPI"; break;
      default: break;
    }
    log_i("  %-32s ch%-3d %4d dBm  %s", WiFi.SSID(i).c_str(), WiFi.channel(i),
          WiFi.RSSI(i), auth);
  }
  WiFi.scanDelete();
}
// Written from the WiFi event task, read from loop() and the web task.
// 2 = AUTH_EXPIRE (TX path, see notes), 15/204 = wrong password,
// 201 = SSID not found (wrong name, or a 5 GHz-only network).
volatile uint8_t g_lastDisconnectReason = 0;
bool g_eventHooked = false;
uint32_t g_lastHeartbeatMs = 0;
constexpr uint32_t kHeartbeatMs = 10000;
}  // namespace

void Net::begin(const Settings& s) {
  hostname_ = s.hostname;
  ssid_ = s.ssid;
  psk_ = s.psk;
  attempts_ = 0;
  mdnsUp_ = false;

  WiFi.persistent(false);
  if (!g_eventHooked) {
    g_eventHooked = true;
    WiFi.onEvent(
        [](arduino_event_id_t, arduino_event_info_t info) {
          g_lastDisconnectReason = info.wifi_sta_disconnected.reason;
        },
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }
  // Own the retry policy outright. The Arduino stack's auto-reconnect fires
  // roughly once a second on failure, underneath and in addition to the
  // logic here — which made the attempt counter meaningless and, worse,
  // saturated the radio (see startAccessPoint()).
  WiFi.setAutoReconnect(false);
  WiFi.setHostname(hostname_.c_str());
  // Sleep costs responsiveness on the web UI for power savings this device,
  // wired to a wall supply, has no use for.
  WiFi.setSleep(false);

  if (ssid_.length() == 0) {
    startAccessPoint();
    return;
  }

  WiFi.mode(WIFI_STA);
  logScan();  // one shot at boot; the log is the diagnostic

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
  applyTxPower("sta");  // after begin: setTxPower needs the radio started
  state_ = NetState::Connecting;
  lastAttemptMs_ = millis();
  attempts_++;
  log_i("connecting to '%s' (attempt %u)", ssid_.c_str(), attempts_);
}

void Net::startAccessPoint() {
  // Re-scan on the way into the fallback. Boot-time output is easy to miss —
  // the USB CDC port has not finished enumerating when it prints — and this
  // is precisely the moment the information is wanted: we are here because
  // the station could not join, and the scan says whether that is signal,
  // security mode, or a genuinely absent network.
  if (ssid_.length() > 0) logScan();

  // AP_STA, not AP, when credentials exist: the setup network must stay
  // continuously visible while the station keeps retrying in the background.
  //
  // An earlier version tore the AP down on every station retry, so it was
  // only broadcasting for a few seconds out of each minute — you had to be
  // scanning at exactly the right moment to see it. A fallback you cannot
  // reliably find is not a fallback, and this is the one path that rescues a
  // device with bad credentials.
  WiFi.mode(ssid_.length() > 0 ? WIFI_AP_STA : WIFI_AP);
  // Log what actually happened rather than assuming: an unchecked softAP()
  // return already cost hours today.
  const bool apOk = WiFi.softAP(ALBUM_AP_SSID);
  if (!apOk) {
    log_e("softAP('%s') FAILED — the setup network is NOT running",
          ALBUM_AP_SSID);
  } else {
    log_i("softAP up: ssid '%s', channel %d, bssid %s", ALBUM_AP_SSID,
          WiFi.channel(), WiFi.softAPmacAddress().c_str());
  }
  applyTxPower("ap");

  // CRITICAL: silence the station before serving the AP.
  //
  // AP and STA share one radio. A station retrying authentication every
  // second — which is what the stack does on failure — starves the AP's
  // beacon transmissions, so the setup network is "up" by every internal
  // measure and yet invisible to every phone in the room. That is a worse
  // failure than not starting the AP at all, because the logs claim success.
  //
  // The station therefore gets a bounded probe window (kApProbeWindowMs) and
  // is then disconnected until the next attempt, leaving the radio free to
  // beacon for the majority of each cycle.
  WiFi.disconnect(false, false);
  staProbing_ = false;

  state_ = NetState::AccessPoint;
  apSince_ = millis();
  lastAttemptMs_ = millis();
  log_i("access point '%s' up at %s (stays up while retrying '%s')",
        ALBUM_AP_SSID, WiFi.softAPIP().toString().c_str(),
        ssid_.length() ? ssid_.c_str() : "-");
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
  // A plain Serial line, not log_*: proves the console path is alive even
  // when nothing else is happening, and says where the network stands.
  if (millis() - g_lastHeartbeatMs > kHeartbeatMs) {
    g_lastHeartbeatMs = millis();
    Serial.printf("[net] %s ssid='%s' attempts=%u ip=%s last_disconnect=%u\n",
                  stateName(), ssid_.c_str(), (unsigned)attempts_,
                  ip().c_str(), (unsigned)g_lastDisconnectReason);
  }

  switch (state_) {
    case NetState::Connecting:
      if (WiFi.status() == WL_CONNECTED) {
        state_ = NetState::Connected;
        attempts_ = 0;
        log_i("connected: %s (rssi %d)", WiFi.localIP().toString().c_str(),
              WiFi.RSSI());
        startMdns();
      } else if (millis() - lastAttemptMs_ > kConnectTimeoutMs) {
        // Auto-reconnect is off, so each attempt is explicitly ours.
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
      // Keep trying the real network in the background so a router that comes
      // back does not need a manual reboot — but WITHOUT dropping the AP, so
      // the setup page stays reachable the whole time. In AP_STA mode both
      // interfaces coexist.
      if (WiFi.status() == WL_CONNECTED) {
        state_ = NetState::Connected;
        attempts_ = 0;
        staProbing_ = false;
        log_i("station joined while in AP mode: %s",
              WiFi.localIP().toString().c_str());
        // Drop the setup AP now that the real network is up; it has served
        // its purpose and leaving it broadcasting is just confusing.
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        startMdns();
      } else if (staProbing_ &&
                 millis() - lastAttemptMs_ > kApProbeWindowMs) {
        // Probe window closed without success — go quiet so the AP can
        // actually be seen and joined.
        staProbing_ = false;
        lastAttemptMs_ = millis();
        WiFi.disconnect(false, false);
        log_i("probe of '%s' failed; radio quiet, AP serving", ssid_.c_str());
      } else if (!staProbing_ && ssid_.length() > 0 &&
                 millis() - lastAttemptMs_ > kRetryMs) {
        staProbing_ = true;
        lastAttemptMs_ = millis();
        log_i("brief probe of '%s' (AP stays up)", ssid_.c_str());
        WiFi.begin(ssid_.c_str(), psk_.c_str());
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

uint8_t Net::lastDisconnectReason() const { return g_lastDisconnectReason; }

int Net::rssi() const {
  return state_ == NetState::Connected ? WiFi.RSSI() : 0;
}

}  // namespace album
