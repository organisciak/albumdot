# Power input protection

> Written after a reverse-polarity incident on 2026-08-05: the 5 V / 8 A
> supply was connected with V+ and GND swapped for a few seconds. The
> ESP32-S3 Mini was destroyed. This file exists so the same wiring mistake
> cannot destroy the next one.

## What reverse polarity actually does

**To the ESP32: fatal, reliably.** The 3.3 V LDO and the ESD structures on
every GPIO present a low-impedance path to the reversed rail. There is no
protection diode on a bare dev board. Assume any board that saw reverse
polarity is scrap, even if it looks fine.

**To a WS2812B array: usually survivable, and this is not intuition — it is
arithmetic.** Each chip has a parasitic substrate diode from GND to VDD.
Reverse the rail and all of them conduct, so the array behaves as N diodes
in parallel and clamps the rail to roughly 0.7 V. Total dissipation is
therefore `I_supply × 0.7 V`, not `I × 5 V`:

| Array | Supply | Total dissipation | Even spread, per LED |
|---|---|---|---|
| 384 LEDs | 8 A | ~5.6 W | ~15 mW |
| 576 LEDs | 8 A | ~5.6 W | ~10 mW |

15 mW per LED is nothing. **The damage is not from the average — it is from
the distribution.** Current concentrates wherever resistance is lowest, i.e.
at the power injection point, falling off along the traces and wires. The
expected failure pattern is a handful of dead LEDs near the injection point
with the rest of the array intact.

A second, separate risk: while the rail was reversed, the LED data lines
were still connected to the controller's GPIOs at whatever potential those
ended up at. The **first LED of each chain** is the most likely data-input
casualty even if its power section is fine.

Also check the 1000 µF input electrolytic if one was fitted. Reverse voltage
across an electrolytic is what makes them vent. Replace it on suspicion —
they are pennies, and a damaged one fails later rather than now.

## Diagnosing the array — least destructive first

Panels are expensive to replace and desoldering one destroys it, so measure
before you cut anything.

### 1. Resistance, no power at all

Disconnect everything. Multimeter across the panel's 5 V and GND pads:

| Reading | Meaning |
|---|---|
| High (kΩ–MΩ) one way, low the other | Normal. The low direction is the parallel body diodes; that is expected. |
| **Near 0 Ω in both directions** | At least one LED failed shorted. Bisect to find it. |
| Open in both directions | Broken trace or a blown bond wire. |

Do this **per panel** at the JST links rather than across the whole array —
one shorted LED reads as a short across everything downstream of it, and
per-panel readings localise it immediately.

### 2. Powered test, current-limited

Never bring the 8 A supply to a suspect array. Use a bench supply at 5 V
with the limit set to **500 mA**, or put a 5 Ω/5 W resistor in series with
the 8 A supply so a dead short draws ~1 A instead of 8 A.

With power but no data, WS2812Bs sit in an undefined state — some light
randomly, most stay dark. Judge by **current**, not by looks:

| Measured idle current | Meaning |
|---|---|
| ~1 mA × LED count (≈380 mA for 384) | Healthy |
| Slams into the current limit | Shorted LED — bisect by unplugging panels |
| Far below expected | Chain is open somewhere upstream |

### 3. Bisect

Power one panel at a time from the injection end outward. The first panel
that misbehaves is the one to work on; everything past it was only reading
as faulty because of the short in front of it.

### 4. Functional test

Once the array passes on current, drive it from a **known-good** controller.
The firmware's identification patterns are exactly the tool: `solid-white`
at low brightness finds dead or wrong-colour pixels, and `index-chase`
finds a chain that breaks partway. See `firmware/README.md`.

## The fix: make it physically impossible

Ranked by how well each one survives a tired human at a bench.

### 1. Polarized connector — do this regardless

The mistake happens on bare wires and screw terminals. It cannot happen on a
keyed connector. Use **XT60** (cheap, 60 A rated, unmistakably keyed) between
the supply and the display, or commit to the barrel jack already in the parts
list and never break it out to flying leads. This is the single highest-value
change and it costs about a dollar.

### 2. P-channel MOSFET ideal-diode — the electrical backstop

A P-FET in the high side conducts when polarity is correct and blocks when it
is reversed, at a fraction of the loss a Schottky would cost.

```
   V+ in ────┬──── S   D ────┬──── V+ to LEDs
             │      ‾|‾      │
             │       G       │
             └──────┬┘       │
   GND ──────────────┴───────┴──── GND
        (gate to GND, body diode facing the load)
```

Pick a P-FET with `V_DS ≥ 30 V`, `V_GS(th)` well below 5 V (logic level), and
`R_DS(on)` low enough that the drop is negligible: at 8 A, a 5 mΩ part drops
40 mV and dissipates 0.3 W. **IRLML6402** suits low-current builds; for the
full 8 A rail use something like an **SIR800DP** or any modern 30 V P-FET in
the same class. Note the body diode orientation — source to the supply, drain
to the load — this is the one detail people get backwards.

Do **not** use a series Schottky here: 0.4 V at 8 A is 3.2 W of heat for a
job the FET does for 0.3 W.

### 3. Fuse + reverse-facing Schottky (crowbar) — the cheap alternative

Inline fuse in V+, and a Schottky cathode-to-V+/anode-to-GND across the
input. Correct polarity: the diode is reverse-biased and idle. Reversed: it
conducts hard and blows the fuse before anything downstream notices. The
project already specs an inline blade fuse, so this is one diode away.

Trade-off versus the P-FET: it is destructive-but-sacrificial (you replace a
fuse) rather than transparent. Both are fine; the FET is nicer to live with.

## Fuses: what they do, and what they don't

A fuse is a deliberately weak link — a thin wire sized to melt before
anything else in the circuit does. That sentence contains the whole design
philosophy, including its limits.

### A fuse protects wiring, not semiconductors

**A fuse would not have prevented the incident above.** Silicon fails in
microseconds; a fuse takes milliseconds to seconds. By the time the fuse
notices, the magic smoke has already left the chip. Fuses exist to stop a
fault from becoming a *fire*, not to keep your controller alive.

Concretely, a fuse protects against:

- a dead short melting the insulation off your wiring
- a sustained overload cooking a connector or a trace
- a supply dumping its full energy into a fault indefinitely

It does nothing about reverse polarity, overvoltage, or ESD. Those are
different threats needing different parts — see the table at the end.

### Why big supplies specifically

This is the part that actually answers "do I need one":

A 1.5 A USB supply is **self-limiting**. Short it and it browns out or shuts
down; it physically cannot deliver enough energy to start a fire. That is
why the breadboard phase of this project needed no fuse.

An 8 A supply can deliver 40 W into a fault *continuously and happily*.
Short a thin wire across it and the wire becomes the fuse — it glows, the
insulation melts, and things catch fire. The fuse is there so that a known,
cheap, contained component fails instead of your wiring.

**The rule: the moment a supply can deliver more current than your thinnest
wire can safely carry, you need a fuse.** For anything at or above a couple
of amps, fit one.

### Fuses are not precision devices

The most common misconception, and it changes how you size them. A fuse does
not blow at its rating — it blows *well above* it, and slowly:

| Current, as % of fuse rating | Roughly when it blows |
|---|---|
| 100 % | Never. This is the rating it carries indefinitely. |
| 135 % | Around an hour |
| 200 % | Seconds |
| 400 %+ | Milliseconds |

Two consequences:

1. **Size the fuse to protect the wire, not to trip at your load.** Pick a
   rating comfortably above maximum normal draw (~125–150 %) and comfortably
   below what the wiring can carry.
2. **If your supply's own current limit is below the fuse's blow threshold,
   the fuse never blows** — the supply's protection is doing the work. A good
   regulated 8 A brick shorted through a 10 A fuse just current-limits at 8 A
   forever; the fuse sits there at 80 % of rating, unbothered. The fuse earns
   its keep when the supply's protection fails, when the supply is cheap and
   unregulated, or when the energy source is a battery (a LiPo will happily
   deliver 100 A into a short — there, the fuse is the *only* thing between
   you and a fire).

### Sizing for this project

- Maximum normal draw is whatever the firmware's ABL budget is set to. With
  an 8 A supply, set the budget to ~7000 mA to leave headroom.
- 18 AWG silicone wire carries ~16 A in free air, comfortably more than the
  supply can produce.
- So: **a 10 A fuse.** Above the 7 A working maximum so it never nuisance-
  blows, well under the wire's capacity so the wire is never the weak link.

Note this supersedes the "7.5–10 A" range in `docs/DESIGN.md` §3, which was
written assuming a 10 A supply. With the ABL budget at 7000 mA, a 7.5 A fuse
sits at 93 % of rating during normal bright playback and will eventually
nuisance-blow. Go with 10 A.

### What to buy

- **Automotive blade fuses (ATO/ATC or Mini)** with an inline holder. Cheap,
  available everywhere, easy to swap, and designed for exactly this DC
  current range. This is the right choice here.
- **Glass cartridge (5×20 mm)** inline holders also work and are common.
- **Resettable polyfuses (PPTC)** self-recover, which is lovely, but they are
  slow and carry meaningful resistance — fine at a few hundred mA, a poor fit
  at 8 A.
- **Fast-blow vs. slow-blow:** slow-blow (time-delay) tolerates the inrush of
  charging the 1000 µF input capacitor. Standard blade fuses are already
  slow enough; don't overthink it.
- **Voltage rating** is irrelevant at 5 V — an arc cannot sustain itself at
  this voltage. It starts to matter above ~48 V DC, where a fuse rated only
  for AC may fail to interrupt the arc (AC self-extinguishes at every zero
  crossing; DC does not).

### Placement

In the **positive lead, as close to the supply as physically possible.** The
fuse protects everything downstream of it, so putting it upstream covers the
most wire. A fuse at the far end of a run leaves that whole run unprotected.

### The layered picture

No single component covers every threat. Each of these is cheap; together
they are the difference between a mistake costing a dollar and costing a
board:

| Threat | What protects you |
|---|---|
| Short circuit, sustained overload, fire | **Fuse** |
| Reverse polarity | **P-FET ideal-diode**, and a **keyed connector** |
| Overvoltage spike | **TVS diode** across the rail |
| Human error at the bench | **Keyed connector** (the one that actually works) |

## Standing rules

- **Never connect the LED supply while USB is also connected.** Reverse
  polarity then puts the fault across the host's USB port too. Check the
  Mac's port with a known-good device before trusting it.
- **Meter the supply leads before every connection.** Ten seconds with a
  multimeter, every time, no exceptions for "it's the same cable as before".
- **Bring a rebuilt rail up current-limited**, then swap to the real supply.
