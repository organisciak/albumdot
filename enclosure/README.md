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
- Quadrants: SW/NE carry male dovetails, SE/NW sockets, so all four print flat and any two neighbors mate.
- Print the eggcrate in **black**; `dovetail_clearance` needs a test-coupon print before committing to full quadrants.

## Workflow

```bash
openscad -o build/eggcrate_q0.stl -D 'part="quadrant0"' eggcrate.scad
openscad -o build/backplate.stl backplate.scad
```

Tracked in beads under **Phase 5: Enclosure** (`bd children albumdot-ef1`).
