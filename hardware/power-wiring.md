# Power wiring for the final build

How to feed 576 LEDs and an ESP32 from one 5 V supply without the controller
becoming the bottleneck — or the fault.

## The one principle

**The ESP32 is a tap off the rail, never a link in the chain.**

The tempting wiring is a chain:

```
   PSU 5V ──→ ESP32 5V pin ──→ LED strip        ✗ WRONG
```

Every amp the LEDs draw then flows through the board's VBUS trace, its
protection diode, and a 2.54 mm header pin. Those are good for perhaps 1–3 A;
the LEDs want up to 8. This is also exactly why the firmware's default power
budget is 850 mA — that number is the *pass-through* limit, and it exists
because of this topology.

The correct wiring is a star from a common distribution point:

```
                                    ┌── 18 AWG ──→ injection point 1 (col 1)
                                    │
  PSU 5V ──[fuse]──[P-FET]──[bus]───┼── 18 AWG ──→ injection point 2 (col 2)
                                │   │
                                │   └── 18 AWG ──→ injection point 3 (col 3)
                                │
                                └────── 22 AWG ──→ ESP32 5V pin
                                                   (~0.35 A peak — that is ALL
                                                    this branch ever carries)

  PSU GND ─────────────────────[bus]── 18 AWG ──→ each injection point
                                    └── 22 AWG ──→ ESP32 GND
```

Now each branch is sized for what it actually carries. The thin wire to the
ESP is not a compromise — it is correct, because that branch only ever sees
the ESP's own ~120 mA average / ~350 mA WiFi-transmit peak.

**The same rule applies to ground.** LED return current must not flow through
the ESP's ground pin either. Both rails star out from the supply.

## Wire gauge

Short runs inside an enclosure, silicone insulation:

| Gauge | Safe current (chassis) | Resistance | Use here |
|---|---|---|---|
| 16 AWG | ~22 A | 13.2 mΩ/m | Main run PSU → bus, if long |
| 18 AWG | ~16 A | 21 mΩ/m | **Power injection runs** |
| 20 AWG | ~11 A | 33 mΩ/m | Short injection runs |
| 22 AWG | ~7 A | 53 mΩ/m | **ESP32 tap** |
| 24 AWG | ~3.5 A | 84 mΩ/m | Data lines |

### At 5 V, voltage drop matters more than ampacity

This is the part people get wrong. A WS2812B browns out and colour-shifts
below about 4.7 V, so you have roughly **0.25 V of budget for the entire
round trip** — far tighter than the wire's thermal rating implies. A wire
can be nowhere near overheating and still ruin the picture.

Worked, for this build:

- **Single 8 A run, 0.5 m each way on 18 AWG:** `8 A × 0.021 Ω/m × 1 m ≈
  0.17 V`. Most of the budget, gone on one wire.
- **Three-point injection, ~2.7 A per run, same wire:** `2.7 × 0.021 × 1 ≈
  0.06 V`. Comfortable.
- **ESP tap, 0.35 A on 22 AWG over 0.5 m:** `0.35 × 0.053 × 0.5 ≈ 0.01 V`.
  Irrelevant, as promised.

This is the real argument for the three injection points in `DESIGN.md` §3 —
not current capacity, but keeping the far pixels above the brownout knee.

## Distribution hardware

Do not twist wires together and tape them. Options, best first:

- **WAGO 221 lever nuts** — the hobbyist answer. Rated well past anything
  here, accept 24–12 AWG, no tools, no cold solder joints, and you can
  redo a branch in seconds. A 5-way and a couple of 3-ways cover this build.
- **Screw terminal strip / barrier block** — fine, cheap, needs periodic
  re-torquing as stranded wire relaxes. Use ferrules on stranded ends.
- **A small distribution PCB** — tidiest for the final enclosure, and the
  natural home for the fuse, P-FET, bulk capacitor and level shifter.

Whatever you use, it lives **downstream of the fuse and the P-FET**, so
everything past it is protected at once.

## USB and the 5 V rail at the same time

Most ESP32 dev boards put a Schottky between USB VBUS and the 5 V pin
specifically so external 5 V cannot backfeed the host port. Most — not all.
**Check yours once with a multimeter in diode mode** between the USB
connector's VBUS pad and the 5 V pin: a diode drop in one direction only is
what you want; continuity both ways means the rails are tied together and
you should not connect both sources at once.

In practice this matters much less now that OTA works: flash over WiFi and
leave USB disconnected during normal operation. Keep the habit of never
having USB and the LED supply live together until you have verified the
diode — that is also what turns a polarity mistake into a problem for the
host port as well as the board.

## Brownout and inrush

When a bright frame switches on, the rail sags. If the ESP sags with it, it
resets — and a display that reboots when it gets bright is a maddening bug to
chase later.

- **1000 µF electrolytic** across 5 V/GND at the distribution point (already
  in the parts list), observing polarity.
- **100–470 µF** local to the ESP tap. Cheap insurance, decouples the
  controller from the LEDs' switching transients.
- **0.1 µF ceramic** at each panel's power pads if you are being thorough.
- The firmware's ABL already caps total draw, which limits how hard the rail
  can be yanked in the first place.

## Data lines

- **74AHCT125 level shifter** — WS2812B wants 5 V logic, the ESP drives 3.3 V.
  Powered from the same 5 V rail. One gate per data line; the chip has four.
- **330–470 Ω series resistor** on each data line, close to the *first LED*,
  not close to the ESP.
- Keep data runs short. If a run must be long, twist it with a ground wire
  back to the same star point — data is referenced to ground, and a thin or
  shared ground return shows up as flicker and wrong colours.

## If you use an open-frame supply

Mean Well LRS and similar are the right choice electrically, but they arrive
with **exposed mains terminals**. Treat that seriously:

- The AC side must end up fully enclosed, with a cover over the terminal
  block and proper strain relief on the inlet.
- Use an **IEC inlet with an integrated fuse** if you are building it into a
  case, and earth the chassis if the chassis is conductive.
- If you would rather not do mains wiring at all, a **sealed desktop brick
  with a moulded barrel plug** is a completely legitimate choice — the mains
  side is someone else's certified problem. Just verify it states OCP.

## Bring-up order for a rebuilt rail

1. Meter the supply leads. Confirm polarity and voltage **before** anything
   is connected. Every time.
2. Power the distribution point only, nothing downstream. Confirm 5 V and
   correct polarity at the bus.
3. Connect the ESP tap alone. Confirm it boots and reaches the network.
4. Connect **one** panel column. Check current draw against expectation
   (~1 mA per LED at idle).
5. Connect the rest. Run `solid-white` at low brightness and watch for
   colour shift at the far end — that is the voltage-drop symptom, and it
   means adding injection points, not turning up the brightness.
6. Raise the firmware's ABL budget to match the supply, leaving headroom
   (7000 mA on an 8 A supply).
