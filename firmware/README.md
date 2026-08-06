# AlbumDot firmware

PlatformIO / Arduino, targeting the **Lolin S3 Mini** (ESP32-S3FH4R2 — 4 MB
flash, 2 MB PSRAM).

```bash
cd firmware
./native/run.sh            # host tests for lib/core — run these first
pio run                    # build
pio run -t upload          # first flash, over USB
pio run -t monitor         # serial log
```

Then open **http://album.local**. The web UI is embedded in the firmware
image (gzipped at build time by `scripts/embed_web.py`), so there is nothing
else to flash; after the first USB flash, updates go over the air:

```bash
curl -X POST -H 'Content-Type: application/octet-stream' \
     --data-binary @.pio/build/s3mini/firmware.bin http://album.local/api/update
```

(or the "Update firmware" button under Device → Maintenance). `pio run -t
uploadfs` exists only as a development override: an `/index.html` on LittleFS
takes precedence over the embedded page, for iterating on the UI without a
firmware build.

The hostname (`album`) is only the first-boot default — it is a runtime
setting under Device → Network, persisted in NVS, so anyone building this
project can rename theirs without touching source. With no WiFi credentials
stored, the device opens a setup AP (`albumdot-setup`); join it and set
SSID/password from the same page.

## Layout

```
firmware/
  lib/core/        pure C++, no Arduino headers — built by native/run.sh
    album_geometry     panel map -> (x,y) to LED index LUT
    album_render       image -> wire bytes (brightness, gamma, power, order)
    album_power        automatic brightness limiter
    album_color        saturation, black floor, gamma LUT, channel order
    album_derez        downscale algorithm registry
    album_framecrop    flood-fill matte detection (the "auto" crop)
    album_palette      hue-reserved palette + per-cell vote algorithm
    album_testpattern  panel identification patterns
    album_settings     the persisted settings struct
  src/             Arduino-side
    main             setup, 60 fps loop
    app              everything wired together; one place that applies settings
    led_output       NeoPixelBus, runtime pins, up to 3 RMT chains
    decode*          JPEG/PNG -> random-access RGB buffer
    art              framebuffer, cached original, re-derez
    config           settings <-> JSON, NVS persistence
    net              WiFi + mDNS, AP fallback
    web_ui           HTTP API
  data/            web UI source (embedded into the image at build time)
  scripts/         embed_web.py — gzips data/index.html into src/generated/
  native/          host test harness
```

The `lib/core` boundary is load-bearing: a wrong panel map is invisible in
code review and shows up only as a scrambled wall, so it is proven on the host
before it ever reaches hardware. Keep Arduino headers out of it.

## First bring-up

The internal wiring of cheap 8×8 panels varies, and the panel chain order is a
property of how yours got soldered. Nothing is hard-coded — determine it by
looking at the wall:

1. Open the web UI → **Panels** → set the test pattern to **Index chase**.
2. Watch a single dot walk the chain. Under *Panel wiring*, adjust
   `serpentine` / `vertical` / `flip X` / `flip Y` until the dot walks
   left-to-right along the top row of each panel and then steps down.
3. Switch to **Gradient**. Correct is black top-left, red top-right, green
   bottom-left, yellow bottom-right, with no visible seams between panels.
4. Switch to **Corners** to confirm the image is not rotated or mirrored.
5. If red and green look swapped, fix **Colour order** under *Display*.

Settings persist in NVS, which survives both `uploadfs` and firmware flashes.

## Power

The default budget is **850 mA**, which is the safe ceiling when LED power is
passed through the board's 5 V pin — the binding constraint there is that
pin's VBUS diode and the board's traces, not the upstream supply. Raise it
from the web UI only once the LEDs have their own 5 V rail.

Be aware of what that budget actually buys. A WS2812B's controller IC draws
roughly 1 mA with its LED fully off, so 576 of them idle at ~576 mA. Add
~120 mA for the ESP and only ~154 mA of an 850 mA budget is left for light —
about 0.5% of full white. The UI shows this breakdown rather than leaving the
dimness a mystery. **A 5 V supply is what unlocks a bright picture**, not a
brighter setting.

The limiter can only scale the modulated portion; fixed draw is fixed. If the
budget cannot cover the display at rest, it blanks rather than pretending.

## API

```bash
# Push album art — the device crops, downscales and colour-corrects.
# The Content-Type header is REQUIRED: without it curl sends
# x-www-form-urlencoded, which the server parses as form fields and the
# binary body never reaches the handler.
curl -X POST -H 'Content-Type: application/octet-stream' \
     --data-binary @cover.jpg http://album.local/api/art

# Push already-correctly-sized pixels: 24*24*3 bytes of RGB888, row-major
curl -X POST -H 'Content-Type: application/octet-stream' \
     --data-binary @frame.rgb http://album.local/api/art/raw

# Re-process the cached original with current settings (algorithm changes)
curl -X POST http://album.local/api/art/reprocess

# Everything the device knows
curl http://album.local/api/state

# Partial settings patch — send only what changes
curl -X POST -H 'Content-Type: application/json' \
     -d '{"display":{"brightness":0.4},"art":{"algorithm":"nearest"}}' \
     http://album.local/api/settings

# Live framebuffer, 1728 raw bytes
curl http://album.local/api/preview -o frame.rgb

curl -X POST 'http://album.local/api/test?pattern=gradient'
curl -X DELETE http://album.local/api/art
curl -X POST http://album.local/api/reboot

# OTA firmware update (reboots into the new image on success)
curl -X POST -H 'Content-Type: application/octet-stream' \
     --data-binary @firmware.bin http://album.local/api/update
```

Bodies are raw, not multipart: `curl --data-binary` is easier for every
programmatic sender than assembling a MIME envelope, and the browser posts a
`File` object directly.

## Adding a derez algorithm

Write one function and add one row to `kAlgorithms` in
`lib/core/album_derez.cpp`:

```cpp
void derezMine(const SourceImage& src, const CropRect& crop,
               uint8_t* out, int outN);
// ...
{"mine", "My algorithm", "One-line hover help.", derezMine},
```

It appears in the web UI picker automatically — the page enumerates the
registry rather than hard-coding a list. Colour post (saturation, black floor)
runs afterwards, so algorithms deal only in resampling.

The `palette` algorithm and the auto crop mode are ports of the winning
strategies from a Python prototyping session on five real covers — the
reasoning, the failed approaches, and the regression cases now encoded in
the host tests live in `docs/derez-notes.md`. Still to write, per
`docs/DESIGN.md` §5: ordered/Bayer dither (Floyd–Steinberg was tried and
reads as noise at this size).

## Notes and gotchas

- **RMT channels are not pins.** The GPIO matrix routes an RMT signal to
  almost any pin, so pin choice is nearly free; the number of chains that can
  clock *simultaneously* is fixed silicon. The S3 has 4 TX channels, so all
  three panel columns get their own line. (The C3 has 2, which is why its
  wiring daisy-chained columns 2 and 3.)
- **NeoPixelBus, not FastLED.** FastLED takes the data pin as a template
  parameter, i.e. a compile-time constant. Every pin here is a setting.
- **`led_output.cpp` carries a shim** mapping `gpio_hal_iomux_func_sel` onto
  `PIN_FUNC_SELECT`. NeoPixelBus 2.8.4's LCD method calls an IDF helper that
  ESP-IDF 5.4 removed; the name is non-dependent inside a template, so it must
  resolve even though only the RMT methods are instantiated. Drop it when
  NeoPixelBus ships an IDF 5.4 release.
- **JPEGDEC and PNGdec must not meet.** Both `#define` `INTELSHORT`,
  `MOTOLONG` and friends with *different* definitions, so sharing a
  translation unit silently gives whichever was included second to any inline
  code that follows. Hence `decode_jpeg.cpp` and `decode_png.cpp`.
- **pioarduino platform, not the registry `espressif32`.** The latter is
  frozen at arduino-esp32 2.x, whose WiFi stack crash-loops on 802.11k/v
  action frames from mesh routers.
- **Uploads are serialised.** Body buffers are file-scope singletons; all
  handlers run on the one AsyncTCP task, so requests do not interleave, but
  two simultaneous uploads would collide. Accepted limit for a single-user
  device.
