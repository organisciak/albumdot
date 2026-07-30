# AlbumDot

> **🚧 Status: early prototyping (July 2026).** This project is in active, early development — hardware is being bench-tested, firmware is scaffolding, and the enclosure is being designed. Nothing here should be assumed to work yet. If you stumbled on this repo: welcome, but check back later.

A 24×24 pixel display for album art, built from nine hand-tiled 8×8 WS2812B panels and driven by an ESP32-S3 Mini.

Send it album artwork over a local web page or MQTT (Home Assistant-ready). It derezzes the image on-device with a selectable downscale algorithm, then layers subtle, beat-aware luminosity effects using an I2S MEMS microphone. The design goal is restraint: a throb you feel more than see, never a light show.

## How it works

- **Display:** 576 WS2812B LEDs — a 3×3 grid of 8×8 panels behind a 3D-printed eggcrate grid and an opal acrylic diffuser, in a shadow-box frame.
- **Brains:** ESP32-S3 Mini (dual core: audio + network on one core, 60 fps rendering on the other), FastLED parallel output on 3 data lines.
- **Art pipeline:** JPEG/PNG in → crop → downscale (box average, nearest neighbor, dominant-color, or dithered) → gamma + saturation + black floor → 24×24 framebuffer.
- **Audio:** ICS-43434 mic → FFT → spectral-flux beat detection → a single beat envelope that effects consume. Default effect is *Luma Throb*: bright pixels swell on the beat, dark pixels barely move, black stays black.
- **Control:** `albumdot.local` web UI with live preview, plus MQTT with Home Assistant discovery — so a Spotify track change can push cover art automatically.

## Repo layout

| Path | What |
|---|---|
| `docs/DESIGN.md` | Full design doc: parts, power budget, firmware architecture, derez pipeline, effects, enclosure |
| `firmware/` | ESP32-S3 firmware (PlatformIO / Arduino framework) |
| `enclosure/` | Parametric OpenSCAD enclosure: backplate, eggcrate grid, bezel |
| `hardware/` | Wiring notes, parts list, as-built measurements |
| `.beads/` | Issue tracking ([beads](https://github.com/gastownhall/beads)) — `bd list` to see the plan |

## Roadmap

Phase 0: single-panel bring-up → Phase 1: the 24×24 slab → Phase 2: art pipeline → Phase 3: MQTT/Home Assistant → Phase 4: audio + effects → Phase 5: enclosure. Details and current state live in the beads tracker.

## License

MIT © Peter Organisciak
