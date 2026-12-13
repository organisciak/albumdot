#pragma once

#include <Arduino.h>

#include "album_settings.h"

// WiFi + mDNS.
//
// Station mode when credentials exist, softAP otherwise, so a device with no
// configuration is still reachable: join the ALBUM_AP_SSID network and the
// same web UI is there to enter credentials into. Falling back rather than
// sitting dark is what keeps a bad password from requiring a serial cable.
//
// The connection is driven from loop() rather than blocking in setup(): the
// render loop should start immediately and keep running whether or not the
// network ever comes up.

namespace album {

enum class NetState : uint8_t {
  Idle,        // no credentials configured
  Connecting,
  Connected,
  AccessPoint,
};

class Net {
 public:
  /** Begin connecting (or start the AP). Non-blocking. */
  void begin(const Settings& s);

  /** Drive reconnection and mDNS. Call every loop. */
  void loop();

  /** Tear down and reconnect with new settings. */
  void restart(const Settings& s);

  NetState state() const { return state_; }
  const char* stateName() const;
  String ip() const;
  String hostname() const { return hostname_; }
  int rssi() const;
  /** Reason code of the last station disconnect (0 = none yet). */
  uint8_t lastDisconnectReason() const;

 private:
  void startStation();
  void startAccessPoint();
  void startMdns();

  NetState state_ = NetState::Idle;
  String hostname_ = ALBUM_HOSTNAME;
  String ssid_;
  String psk_;
  uint32_t lastAttemptMs_ = 0;
  uint32_t attempts_ = 0;
  uint32_t apSince_ = 0;
  bool staProbing_ = false;  // station is inside its bounded AP-mode probe
  bool mdnsUp_ = false;
};

}  // namespace album
