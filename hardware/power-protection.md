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

## Standing rules

- **Never connect the LED supply while USB is also connected.** Reverse
  polarity then puts the fault across the host's USB port too. Check the
  Mac's port with a known-good device before trusting it.
- **Meter the supply leads before every connection.** Ten seconds with a
  multimeter, every time, no exceptions for "it's the same cable as before".
- **Bring a rebuilt rail up current-limited**, then swap to the real supply.
