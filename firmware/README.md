# AlbumDot firmware

PlatformIO project (Arduino framework, ESP32-S3). Not yet scaffolded — Phase 0 (single-panel bring-up) starts here.

Planned layout:

```
firmware/
  platformio.ini        # lolin_s3_mini env
  src/
    main.cpp            # setup, core pinning
    display/            # XY map, FastLED parallel driver, gamma/power
    derez/              # decode + downscale algorithms + color post
    audio/              # I2S capture, FFT, beat envelope
    net/                # web UI, MQTT/HA discovery, mDNS
  data/                 # LittleFS web UI assets
```

See `docs/DESIGN.md` §4 for the two-core architecture and library choices.
