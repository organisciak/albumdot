# AlbumDot enclosure

Parametric OpenSCAD. **All dimensions live in `dimensions.scad`** — everything else derives from it. Values marked `[MEASURE]` are placeholders until the panels are measured (checklist in `hardware/README.md`).

| File | Part |
|---|---|
| `dimensions.scad` | Single source of truth for every measurement |
| `eggcrate.scad` | 24×24 pixel-isolation grid; full or 2×2 dovetailed quadrants |
| `backplate.scad` | Panel field + vents + keyholes (component mounts TODO) |
| `bezel.scad` | Shadow-box frame ring (fastening decision TODO) |
| `assembly.scad` | Exploded view for visual sanity checks |

## Design decisions baked in

- The eggcrate uses **uniform `cell_pitch = slab_size / 24`**, not the LED pitch. The grid defines the visible pixel positions; the slightly-wider inter-panel gaps disappear because each cell still captures its LED (see DESIGN.md §1).
- **Printer: Bambu Lab P2S (256×256×256).** The full grid (~199 mm) and backplate (~207 mm) each print in one piece — `quadrant_split = false` by default. The dovetailed 2×2 quadrant mode remains available for warp management; SW/NE carry male dovetails, SE/NW sockets, so all four print flat and any two neighbors mate. Clearance starts at the house 0.2 mm/side; coupon-test before a full quadrant print.
- **Thin walls:** grid walls are 0.8–1.0 mm — deliberately below the house 1.2 mm minimum (they're non-structural light baffles). At 0.9 mm that's 2×0.45 mm perimeters with a 0.4 nozzle; if the slicer drops walls, enable *Detect thin wall* (see 3d-print LEARNINGS 2026-07-09).
- Print the eggcrate in **black**.

## Workflow

```bash
openscad -o build/eggcrate_q0.stl -D 'part="quadrant0"' eggcrate.scad
openscad -o build/backplate.stl backplate.scad
```

Tracked in beads under **Phase 5: Enclosure** (`bd children albumdot-ef1`).
