// AlbumDot — bezel / frame
// Shadow-box border clipping the sandwich together:
// backplate -> panels -> eggcrate -> diffuser -> bezel lip.
// SCAFFOLD: overall ring is parametric; snap-fit vs M3 decision pending.

include <dimensions.scad>

// stack height the bezel side wall must cover
stack_h = backplate_thickness + panel_thickness + led_height
        + grid_depth + diffuser_thickness;

module bezel() {
    inner = slab_size - 2 * bezel_lip;          // visible opening
    outer = outer_size + 2 * bezel_wall + 2 * tol;

    difference() {
        // outer shell: face + side walls
        translate([-bezel_wall - tol, -bezel_wall - tol, 0])
            cube([outer, outer, stack_h + bezel_face * 0 + 2]);

        // hollow for the sandwich (everything behind the face)
        translate([-tol, -tol, 2])
            cube([outer_size + 2 * tol, outer_size + 2 * tol, stack_h + 1]);

        // front opening
        translate([(outer_size - inner) / 2, (outer_size - inner) / 2, -0.5])
            cube([inner, inner, 3]);
    }

    // TODO [albumdot-ef1.4] after measurements:
    //  - choose snap-fit cantilevers vs 4x M3 bosses from the back
    //  - diffuser pocket depth check (diffuser_thickness + clearance)
    //  - split into printable sections if outer > bed_size
}

bezel();
