# AlbumDot — 24×24 Album Art Pixel Display

*Design doc & parts plan — v0.1, July 2026*

A 24×24 WS2812B matrix (nine 8×8 panels, hand-tiled) driven by an ESP32-S3 Mini. It accepts album artwork over a `.local` web page or MQTT (Home Assistant-ready), derezzes it on-device with selectable algorithms, and layers subtle, beat-aware luminosity effects using an I2S MEMS microphone. Design goal: restrained — a throb you feel more than see, never a light show.

---

## 1. Display: nine 8×8 WS2812B panels → 24×24

*(Note: the chips are WS2812B — "WS2012" is a common listing typo.)*

- **576 LEDs total**, arranged as a 3×3 grid of panels.
- 24×24 is a genuinely good album-art resolution — cover art is designed to survive thumbnailing, and at 576 pixels most iconic covers are recognizable at a glance.
- **Measure your panel pitch before designing anything mechanical.** Rigid 8×8 PCB panels are usually 8 mm pitch (~65 × 65 mm board); flexible ones vary (often ~9.2 mm). The enclosure and diffuser grid are built around this number.
- **Panel-edge pitch problem:** when you butt two 65 mm boards together, the gap between the last column of one panel and the first column of the next is slightly more than 8 mm. Either sand/file board edges to true 64 mm, or accept it — behind a diffuser grid it disappears, because the grid defines the visible pixel positions.

### Wiring & coordinate mapping

- Chain panels serpentine at the panel level (row of 3 →, row of 3 ←, row of 3 →), and note each panel's internal layout (most 8×8s are themselves serpentine, some are progressive).
- Don't fight the topology in wiring — fix it in software with an `XY(x, y) → index` lookup table generated once at boot. FastLED's `XYMap` handles exactly this; a 576-entry `uint16_t` table costs ~1.2 KB.
- **Optional but recommended:** split the chain into **3 parallel data lines** (one per panel row, 192 LEDs each). FastLED's ESP32-S3 parallel drivers (I2S/LCD peripheral) clock multiple pins simultaneously, cutting frame write time ~3× and giving you headroom for 60 fps effects while Wi-Fi runs. One data line for all 576 also works fine to start (576 × 30 µs ≈ 17.3 ms ≈ 55 fps max).

---

## 2. Controller: ESP32-S3 Mini (not C3)

| | **S3 Mini (pick this)** | C3 Mini |
|---|---|---|
| Cores | 2 × LX7 @ 240 MHz | 1 × RISC-V @ 160 MHz |
| PSRAM | 2 MB on Lolin S3 Mini | none |
| I2S mic in | yes, dedicated peripheral | yes but contended |
| Parallel LED out | yes (LCD/I2S peripheral) | RMT only |
| Fit for this project | audio + Wi-Fi + render, each in its own lane | everything on one core |

The C3 can run LEDs + web UI, but the moment you add FFT-based beat detection alongside Wi-Fi and 60 fps rendering, the single core becomes the bottleneck — WLED's audio-reactive community hit exactly this wall on C3. The S3 lets you pin audio capture + analysis to one core and rendering + network to the other. The **Lolin/Wemos S3 Mini** (ESP32-S3FH4R2: 4 MB flash, 2 MB PSRAM) is the sweet spot; PSRAM comfortably holds decoded JPEG scratch buffers.

### Support electronics

- **Level shifter:** WS2812B wants 5 V data; the ESP outputs 3.3 V. Use a **74AHCT125** (one gate per data line — conveniently 4 gates on the chip, enough for 3 parallel lines).
- **330–470 Ω resistor** in series on each data line, close to the first LED.
- **1000 µF electrolytic** across 5 V/GND at the PSU entry.
- **Mic:** **ICS-43434** I2S MEMS breakout — the INMP441 everyone's tutorials use has been discontinued; the ICS-43434 is its drop-in successor with better noise floor. (SPH0645 works too but has known I2S quirks on ESP32.)

---

## 3. Power budget

- Theoretical max: 576 × 60 mA = **34.6 A** at full white, full brightness. You will never run this.
- Realistic: album art averages maybe 30–40 % of full white, and this thing lives in a room, not a stadium. A global brightness cap of ~40 % is still *bright*.
- **Spec: 5 V / 10 A (50 W) PSU**, with firmware enforcement: `FastLED.setMaxPowerInVoltsAndMilliamps(5, 8000)` — FastLED scales brightness down automatically if a frame would exceed the cap. Belt and suspenders.
- **Power injection:** inject 5 V/GND at each panel row (3 points minimum), not just the chain start — 18 AWG silicone wire for the injection runs. Without injection, far pixels brown-shift when the display runs bright.
- Inline **automotive blade fuse** on the 5 V input, in the positive lead as close to the supply as possible. Size it to protect the *wiring*, not to trip at your load: comfortably above the ABL budget (fuses don't blow until ~135 % of rating and take an hour to do it there) and well under the wire's capacity. With a 7000 mA ABL budget on 18 AWG, that's **10 A**. Fuses guard against fire, not against dead semiconductors — see `hardware/power-protection.md`. Barrel jack (5.5×2.1) or USB-C PD trigger board set to 5 V.
- **Reverse-polarity protection is not optional** — a P-channel MOSFET ideal-diode in the high side, plus a *keyed* connector (XT60) so the supply physically cannot be attached backwards. This was learned the expensive way: a few seconds of reversed 5 V destroyed an S3 Mini outright. A WS2812B array usually survives the same fault (all the substrate diodes conduct in parallel and clamp the rail to ~0.7 V, so total dissipation is amps × 0.7 V, not amps × 5 V) but the LEDs nearest the injection point take the concentrated current and do die. Full analysis and the diagnosis procedure: `hardware/power-protection.md`.
- Power the ESP from the same 5 V rail (VBUS pin), common ground everywhere.

---

## 4. Firmware architecture

Arduino framework on PlatformIO. Two-core split:

```
Core 0                          Core 1
──────                          ──────
Wi-Fi / AsyncWebServer          Render loop @ 60 fps
MQTT client                     ├─ base layer: derezzed art (24×24 RGB)
mDNS (albumdot.local)           ├─ effect layer: modulation (throb, ghost…)
Image decode + derez            ├─ gamma + power limiting
I2S mic capture + FFT           └─ FastLED.show() (parallel driver)
Beat envelope → shared state
```

Shared state between cores is small and lock-light: the 1.7 KB art framebuffer (double-buffered, swapped atomically), a beat envelope float, and a settings struct.

**Key libraries:** FastLED (parallel S3 driver + XYMap + power management), ESPAsyncWebServer, JPEGDEC + PNGdec (fast decoders by bitbank2), ArduinoJson, an async MQTT client, arduinoFFT (or a hand-rolled 512-pt radix-2 — trivial at this size).

**Memory reality check:** framebuffer 576 × 3 = 1.7 KB; a decoded 640×640 JPEG needs ~40 KB per MCU row band with JPEGDEC's callback model (it decodes in strips, so you never hold the full bitmap — you accumulate directly into the 24×24 box-filter accumulators). Nothing here stresses even the non-PSRAM path; PSRAM is pure luxury for caching recent artwork.

---

## 5. The derez pipeline

Input (JPEG/PNG up to ~1024×1024, via upload or MQTT-delivered URL) → crop window → downscale algorithm → color post → framebuffer.

### Crop options (web UI, live preview)

- **Fill (center-crop to square)** — default; album art is usually square already.
- **Fit with bars** — letterbox with black or dominant-color bars.
- **Manual pan/zoom** — drag a crop square in the browser preview. Great for zooming into a face or logo when full art doesn't read at 24×24.

### Downscale algorithms (the fun menu)

1. **Box average (area sampling)** — default. Each output pixel = mean of its source region. Faithful, smooth, "correct."
2. **Nearest neighbor** — one sample per pixel. Crunchy, aliased, maximum retro. Some covers look *better* this way.
3. **Dominant color per cell** — tiny k-means (k=2–3) per source region, take the biggest cluster. Preserves hard edges and text far better than averaging, which mushes contrast into gray. Slow-ish but you only run it once per image.
4. **Box + Floyd–Steinberg dither** — error-diffuse what averaging loses. At 24×24 dithering is *visible as texture*, which can look great or noisy depending on art. Offer ordered/Bayer as a calmer variant.

### Color post (applies to all algorithms)

- **Gamma correction (~2.2 LUT)** — non-negotiable; without it WS2812 midtones wash out badly.
- **Saturation boost (adjustable, default +15–20 %)** — low-res art reads dramatically better slightly oversaturated.
- **Black floor** — LEDs can't do subtle near-blacks; crush values below ~8/255 to 0 so dark regions are truly off instead of dim-gray static.

A browser-side canvas *could* do all this, but keeping derez on-device means the MQTT/HA path and the upload path produce identical results, and swapping algorithms re-processes the cached original without re-upload.

---

## 6. Beat-aware effects (the restrained kind)

### Audio pipeline

I2S capture from ICS-43434 @ 16 kHz mono → 512-sample windows (32 ms) → FFT → sum energy in the bass bins (~40–160 Hz) → **spectral-flux beat detection**: compare instantaneous bass energy to a rolling average + adaptive threshold; a positive flux spike = beat. Output is a single **beat envelope**: instant attack, exponential decay (~250–400 ms), normalized 0–1. Effects consume only this envelope — the audio code never touches pixels.

Auto-gain (slow AGC over ~10 s) so it works at whisper and party volume without a knob. A "sensitivity" slider in the UI scales the threshold for tuning.

### Effect: Luma Throb (the right default)

Per-pixel luminosity modulation, weighted by the pixel's own brightness:

```
factor = 1.0 + depth × envelope × luma(pixel)^1.5
```

Bright pixels swell on the beat; dark pixels barely move; black stays black. The `^1.5` keeps mids subtle so only the art's highlights carry the pulse. `depth` capped at ~0.25 in the UI — the ceiling *is* the taste enforcement. Result: the artwork breathes with the music instead of flashing at you.

### Other effects in the same spirit

- **Ghost / echo:** on each beat, blend a ~20 % copy of the previous frame back in with 1-pixel offset alternating direction — a subtle double-exposure shiver that decays with the envelope.
- **Bloom:** beat envelope drives a tiny box-blur radius (0 → 1 px) — highlights briefly halo, then snap back to crisp.
- **Breathe (no-audio fallback):** slow 8-second sinusoidal luma swell when no beats detected for 5 s, so the display never looks dead.

### Non-art visualizations

- **Pong:** ball bounces around the frame over the art dimmed to ~30 %; ball takes the dominant art color, leaves a 3-frame trail. On beat, the ball gets 1 px larger for one decay.
- **Spectrum tile:** 24 bass-to-treble columns rising from the bottom over dimmed art, colored from a palette extracted from the artwork (dominant + complementary).
- **Art-palette lava:** slow Perlin-noise field colored entirely from the current album's extracted 4-color palette — abstract screensaver that still *belongs* to the record.

Effects are a stack: `base art → [modulation effect] → [overlay effect] → output`, each independently selectable.

---

## 7. Control: web UI + MQTT / Home Assistant

### `albumdot.local` (mDNS + AsyncWebServer)

Single-page UI, served from LittleFS: drag-and-drop / photo-picker upload, live 24×24 preview (WebSocket pushes the actual framebuffer, so the preview is truthful), algorithm picker, crop tool, brightness, effect + depth, sensitivity, and an MQTT settings pane. Mobile-first layout since you'll mostly grab your phone.

### MQTT (Home Assistant discovery)

Publish HA discovery configs so it appears automatically as a device with entities — `light.albumdot` (on/off + brightness), `select.derez_algorithm`, `select.effect`, `number.effect_depth`, plus a `sensor.beat_bpm` for fun.

Art delivery topic: `albumdot/art/set` accepting either a URL (ESP fetches it — right move for HA, since `media_player` entities expose `entity_picture` URLs) or raw base64 JPEG for senders that prefer pushing.

The eventual HA automation is then three lines: on `media_player.spotify` track change → publish `entity_picture` URL to `albumdot/art/set`. The device does the rest. (Later upgrade path: the ESP subscribes to HA's media player state directly, zero automation needed.)

**Reference point:** WLED + its sound-reactive fork already proves this whole hardware pattern works — but its album-art pipeline doesn't exist, and that pipeline is the heart of this project, so custom firmware is the right call. Steal WLED's wiring wisdom, not its codebase.

---

## 8. Enclosure (3D-printed)

Assume 8 mm pitch / 65 mm panels → **~196 × 196 mm active face**. Verify against actual panels first.

Four-part sandwich, back to front:

1. **Backplate:** mounts the nine panels (M2 standoffs or printed bosses + VHB tape), the S3 Mini, level shifter (perfboard or tiny PCB), PSU entry + fuse, and cable channels for the three power-injection runs. Mic mounts here at an **edge port with a small acoustic hole** — physically isolated from the LED PSU wiring to keep electrical noise out, and *not* facing the diffuser (LED PWM whine is real).
2. **Eggcrate grid:** the piece that makes it look good. 24×24 cells at your pitch, ~10–12 mm deep walls, ~0.8–1.0 mm wall thickness, **printed in black**. It optically isolates every pixel (no bleed), hides the inter-panel gaps completely, and defines the crisp "pixel" look. At 196 mm it may exceed your bed — design it as 2×2 interlocking quadrants with dovetail joints.
3. **Diffuser:** 2–3 mm **opal/milk acrylic** sheet (buy, don't print — far more even), sitting directly on the eggcrate. Alternative: 2 layers × 0.6 mm white PLA printed sheet if you want full-printed.
4. **Frame/bezel:** slim border clipping the sandwich together — shadow-box style. Screwless snap-fit or four M3s from the back.

Ventilation slots top and bottom of the backplate (50 W worst-case has real heat, though typical draw will be 5–15 W). Wall-mount keyhole + desk stand foot, both.

---

## 9. Parts list

| Part | Qty | Est. cost |
|---|---|---|
| WS2812B 8×8 panels | 9 | *(have)* |
| Lolin S3 Mini (ESP32-S3FH4R2) | 1 | ~$8 |
| ICS-43434 I2S mic breakout | 1 | ~$6 |
| 74AHCT125 level shifter | 1 | ~$1 |
| 5 V 10 A PSU + barrel jack + fuse holder | 1 | ~$15–20 |
| XT60 pair (keyed supply connector) | 1 | ~$1 |
| P-channel MOSFET, 30 V logic-level, low R_DS(on) (e.g. SIR800DP) | 1 | ~$1 |
| 1000 µF cap, 330–470 Ω resistors, 18 AWG silicone wire, JST-SM connectors | — | ~$10 |
| Opal acrylic ~200×200×3 mm | 1 | ~$8 |
| M2/M3 hardware, standoffs | — | ~$5 |
| **Total (beyond panels + filament)** | | **~$55–60** |

Buy a spare S3 Mini; at $8 you'll want one on the bench.

---

## 10. Build roadmap

**Phase 0 — Single-panel bring-up.** One 8×8, breadboard, FastLED blink + XY mapping sanity. Verify your panels' internal layout (serpentine vs progressive) here — it dictates the lookup table.

**Phase 1 — The 24×24 slab.** Solder the 3×3 array, 3 data lines, power injection, level shifter. Test pattern: XY gradient + pixel-chase to catch any mapping/soldering error immediately. This phase is mostly patience and flux.

**Phase 2 — Art pipeline.** Web upload → JPEG decode → box-average derez → display, with gamma + saturation post. First "whoa" moment. Add remaining algorithms + crop UI + WebSocket preview.

**Phase 3 — MQTT + HA.** Discovery, art-by-URL, the Spotify automation. Now it's an appliance.

**Phase 4 — Audio.** Mic in, FFT, beat envelope, Luma Throb. Tune the depth ceiling on real music in a real room. Then ghost, bloom, pong.

**Phase 5 — Enclosure.** Measure everything as-built, print backplate → eggcrate quadrants → bezel, buy-cut the acrylic. (Phases 2–4 can happen with the slab leaning against a wall — don't block firmware fun on printing.)

---

## 11. Gotchas to know in advance

- **Wi-Fi vs LED timing:** classic single-pin RMT output can glitch when Wi-Fi interrupts fire. The S3 parallel (LCD/I2S) driver + rendering on the non-Wi-Fi core sidesteps this. If you see flicker during network activity, this is why.
- **Panel layout surprises:** cheap 8×8s ship in at least three internal layouts. Phase 0 exists to catch this.
- **Mic placement:** keep the ICS-43434 away from the PSU and LED data lines; twisted-pair its I2S wires if runs are long.
- **JPEG orientation:** phones upload EXIF-rotated images; honor the orientation tag or portraits arrive sideways.
- **The restraint knob:** the difference between "classy" and "casino" is almost entirely `depth ≤ 0.25` and decay ≥ 250 ms. Enforce it in defaults, allow override in a hidden "party" toggle you'll deny adding.
