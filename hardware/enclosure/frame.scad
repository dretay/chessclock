// Slim picture-frame enclosure for the LicheePi Nano trip countdown frame
// (5" 800x480 resistive-touch panel + Lichee Pi Nano board).
//
// The rim is only as deep as the screen; the electronics live in a box on
// the back. Four printed parts:
//   frame   - front bezel; print face down. The screen drops in from the back.
//   back    - back plate; print outside face down (pads up). It sits flush in
//             a recess in the frame's back and is held by M3 self-tapping
//             screws. Pads on its inner face clamp the panel's rim against
//             the front lip, and it has an opening under the carrier.
//   carrier - box for a 90 x 70 protoboard, screwed onto the plate over the
//             opening from the panel side; print roof down.
//   cradle  - desk stand the frame rests in, tilted back. Nothing attaches,
//             so the frame lifts straight out.
// back_style = "pod" instead gives the older one-piece cover with a small pod
// for the Lichee Pi Nano itself, and no carrier.
//
// Export one part at a time, e.g.:
//   openscad -D 'part="frame"'   -o frame.stl   frame.scad
//   openscad -D 'part="back"'    -o back.stl    frame.scad
//   openscad -D 'part="carrier"' -o carrier.stl frame.scad
//   openscad -D 'part="cradle"'  -o cradle.stl  frame.scad
// part="assembly" shows everything in place (for checking, not printing).
//
// The defaults are for the 5" panel. frame-7in.scad includes this file and
// overrides them for Adafruit's 7" panel.
//
// Coordinates: x across the screen, y up the screen (as seen from the front),
// z from the front face (z = 0) towards the back. The panel outline is
// centred on x = y = 0, and its ribbon cable leaves the bottom edge.

part = "assembly";   // [frame, back, carrier, cradle, assembly]

/* [Screen] - measure your panel and adjust */
panel_w = 120.7;     // outline width
panel_h = 75.8;      // outline height
panel_t = 4.8;       // LCD (~3.05) + resistive touch layer on top
active_w = 108.0;    // visible display area
active_h = 64.8;
active_dx = 0;       // offset of the visible area's centre from the outline's
active_dy = 0;       // centre (+x right, +y up, seen from the front)
window_margin = 1.0; // window is this much bigger than the visible area on each
                     // side, so the bezel never presses on the touch area
fit = 0.4;           // clearance around the panel
ribbon_room = 4;     // extra space below the panel for the ribbon cable's fold
// The ribbon leaves the bottom edge as a wide section carrying a few parts,
// then a narrower tail steps off to one side. The positions below are
// measured from the left edge as seen from the BACK of the panel (the side
// the ribbon is on); seen from the front, that is the right edge.
ribbon_left = 26;    // measured: wide section starts this far from that edge
ribbon_wide = 47;    // measured: width of the wide section
tail_w = 21;         // measured: width of the tail that plugs into the board
tail_left = 26;      // assumed: the tail's edge lines up with the wide section's
ribbon_w = ribbon_wide + 3;                                // gap kept clear at the bottom
// convert to front-view x (seen from the back, left is +x)
ribbon_x = panel_w / 2 - ribbon_left - ribbon_wide / 2;    // (panel rests on shelves either side)

/* [Frame] */
border = 10;         // frame width around the panel
front_t = 1.6;       // thickness of the front face
foam_gap = 2.5;      // behind the panel: room for the parts on the folded ribbon
                     // (assumed up to ~2 mm tall) and foam that presses the panel forward
back_t = 1.6;        // back cover thickness (sits flush in a recess)
rebate_wall = 2.0;   // frame wall left outside the back cover's recess
corner_r = 3;        // outer corner rounding
chamfer = 1.0;       // bevel on the window's front edge
even_sides = true;   // widen the frame's narrower side when active_dx isn't 0, so
                     // the left and right borders around the window match

/* [Screws: M3 self-tapping] */
pilot_d = 2.5;       // pilot hole in the frame
pilot_depth = 6.5;
clear_d = 3.4;       // clearance hole in the back cover
head_d = 6.2;        // countersunk head diameter
head_depth = 1.4;
mid_screws = false;  // also one in the middle of the top and bottom (bigger frames)

/* [Lichee Pi Nano pod] - where the board sits, seen from the front */
nano_w = 25.4;
nano_h = 33.0;
ribbon_free = 44;    // measured: ribbon length from the panel's edge to where its
                     // copper contacts start
fold_allowance = 7;  // ribbon used up folding around the panel's bottom edge (estimate)
nano_x = panel_w / 2 - tail_left - tail_w / 2;    // board centre, left-right: under the tail
// The ribbon comes up the back and plugs into the bottom end of the board.
nano_y = -panel_h / 2 + ribbon_free - fold_allowance - 1 + nano_h / 2;
pod_depth = 9;       // room behind the panel inside the pod (board + parts)
pod_clear = 1.5;     // space around the board inside the pod
pod_slack = 6;       // extra room up and down, since the fold allowance is a guess
pod_slack_x = 4;     // extra room left-right, since the tail's position is assumed
pod_wall = 1.6;
usb_side = "top";    // [left, right, top, bottom] side of the pod facing the
                     // board's micro-USB port (seen from the front). The port is
                     // on the end opposite the ribbon connector, and the ribbon
                     // comes up from the panel's bottom edge, so it faces up.
usb_w = 12;          // opening for the plug
usb_h = 8;

/* [Back cover style] */
back_style = "carrier"; // [pod, carrier, pi] pod: the board sits in a small pod moulded
                     // into the cover. carrier: the cover is a plate with an opening,
                     // and a separate box (part="carrier") holding a protoboard screws
                     // onto it over the opening. pi: the same, but the box holds a
                     // Raspberry Pi 3 B with an Adafruit DPI Kippah (frame-pi3.scad).
press_pads = true;   // pads on the cover's inner face that press on the panel's
                     // metal rim, holding it against the front lip (instead of foam)
pad_w = 3;           // pad width
pad_len = 18;        // pad length along the edge
pad_inset = 1;       // pad's outer edge is this far inside the panel's outline
pad_press = 0.4;     // how far the pads reach past the panel's back face: the
                     // squeeze, taken up by the cover flexing when screwed down
pad_ribbon_gap = 3;  // pads stay this far clear of the ribbon each side

/* [Board carrier] - used when back_style = "carrier" */
pcb_w = 90;          // protoboard, as it lies seen from the back (90 x 70 = landscape)
pcb_h = 70;
pcb_hole_inset = 2.5; // M3 hole centre to the board's edges (measure yours)
pcb_stack = 15;      // board plus its tallest part
standoff_h = 5;      // standoffs off the carrier's roof (clears solder tails)
standoff_d = 6.5;
pcb_pilot_depth = 6; // pilot for M3 self-tapping into the standoffs
carrier_clear = 1;   // around the board
carrier_air = 1.5;   // between the tallest part and the cover plate
carrier_wall = 2;
carrier_roof = 2;
carrier_x = 0;       // board centre (+x is on the left seen from the front, as the
                     // panel's ribbon values are)
carrier_y = 0;
carrier_pilot_depth = 8; // carrier is held by 4 screws from the panel side of the plate
lug_d = 8;           // corner lugs those screws go into
cable_side = "top";  // [left, right, top, bottom, none] notch for the power cable,
cable_w = 14;        // at the carrier's open edge (seen from the front)
cable_h = 10;
vents = true;        // slots in the carrier's roof

/* [Raspberry Pi carrier] - used when back_style = "pi" */
// A Pi 3 B with the Kippah on its GPIO header, screwed to the carrier's roof
// upside down: the Kippah, USB and Ethernet face the panel. Positions on the
// Pi (u, v) are in mm from its SD-card end and from its HDMI edge. The HDMI
// edge faces down, so the Kippah's ribbon connector (on that edge) meets the
// panel's ribbon coming up from the bottom; the USB/Ethernet end faces the
// middle of the panel.
pi_w = 85;
pi_h = 56;
pi_t = 1.4;
pi_holes = [[3.5, 3.5], [61.5, 3.5], [3.5, 52.5], [61.5, 52.5]]; // M2.5
pi_tall = 16;        // USB stack above the Pi's top face (its tallest part)
pi_port_out = 2.5;   // USB/Ethernet stick out past the Pi's edge
pi_standoff_h = 3;   // Pi's underside (microSD card, solder tails) off the roof
pi_pilot_d = 2.2;    // M2.5 self-tapping
kippah_fpc_u = 29;   // centre of the Kippah's 40-pin connector (Adafruit's board file;
                     // photo agrees), lined up with the panel's ribbon tail
kippah_fpc_z = 13.6; // its contacts above the Pi's top face: header base 2.5 + socket
                     // 8.5 + Kippah 1.6 + ~1
kippah_usb_u = 52.7; // the Kippah's micro-USB (touch), also on the HDMI edge
power_u = 10.6;      // the Pi's micro-USB power
pi_y = -21;          // y of the Pi's HDMI edge: lower leaves the ribbon more slack
pi_bay = 8;          // room below the HDMI edge for the ribbon's bend and the plugs
pi_clear = 1;

/* [Desk cradle] */
tilt = 15;           // lean back from vertical
cradle_w = 140;      // arms either side of the board carrier (84 for the pod)
cradle_depth = 45;   // how far the base reaches behind the frame
arm_h = 42;          // height of the back supports (must end below the pod)
arm_w = 12;          // the back supports are two arms either side of the pod or carrier

$fn = 48;

// ---------------------------------------------------------------- derived

pocket_x0 = -panel_w / 2 - fit;
pocket_x1 = panel_w / 2 + fit;
pocket_y0 = -panel_h / 2 - fit - ribbon_room;
pocket_y1 = panel_h / 2 + fit;
outer_x0 = pocket_x0 - border - (even_sides ? max(0, -2 * active_dx) : 0);
outer_x1 = pocket_x1 + border + (even_sides ? max(0, 2 * active_dx) : 0);
outer_y0 = pocket_y0 - border;
outer_y1 = pocket_y1 + border;
panel_back = front_t + panel_t;               // z of the panel's back face
rim_depth = panel_back + foam_gap + back_t;   // overall thickness of the rim
cover_z = rim_depth - back_t;                 // z of the back cover's inner face
cover_x0 = outer_x0 + rebate_wall;            // the cover sits inside this
cover_x1 = outer_x1 - rebate_wall;
cover_y0 = outer_y0 + rebate_wall;
cover_y1 = outer_y1 - rebate_wall;
screws = [for (sx = concat([outer_x0 + border / 2 + 0.5, outer_x1 - border / 2 - 0.5],
                           mid_screws ? [(outer_x0 + outer_x1) / 2] : []))
          for (sy = [outer_y0 + border / 2 + 0.5, outer_y1 - border / 2 - 0.5]) [sx, sy]];
// pod, inside and out
pod_in = [nano_w + 2 * pod_clear + pod_slack_x, nano_h + 2 * pod_clear + pod_slack];
pod_out = pod_in + [2 * pod_wall, 2 * pod_wall];
pod_top = panel_back + pod_depth;              // z of the pod's inner roof
pod_height = pod_top + pod_wall - rim_depth;   // how far the pod stands off the back
// board carrier: cavity (open towards the plate) and outside, in x/y
cav = [pcb_w + 2 * carrier_clear, pcb_h + 2 * carrier_clear];
cav_depth = standoff_h + pcb_stack + carrier_air;
carrier_out = cav + [2 * carrier_wall, 2 * carrier_wall];
carrier_height = cav_depth + carrier_roof;     // how far it stands off the back
lug_off = lug_d / 2 - 1;                       // lug centre beyond the outer corner
carrier_screws = [for (sx = [-1, 1]) for (sy = [-1, 1])
    [carrier_x + sx * (carrier_out[0] / 2 + lug_off), carrier_y + sy * (carrier_out[1] / 2 + lug_off)]];
// the plate's opening under the carrier: the carrier's cavity, but kept inside
// the press pads where the panel is too short for both (the 5" one)
pad_xe = panel_w / 2 - pad_inset - pad_w;      // inner edges of the pads
pad_ye = panel_h / 2 - pad_inset - pad_w;
hole_x0 = press_pads ? max(carrier_x - cav[0] / 2, -pad_xe + 0.5) : carrier_x - cav[0] / 2;
hole_x1 = press_pads ? min(carrier_x + cav[0] / 2,  pad_xe - 0.5) : carrier_x + cav[0] / 2;
hole_y0 = press_pads ? max(carrier_y - cav[1] / 2, -pad_ye + 0.5) : carrier_y - cav[1] / 2;
hole_y1 = press_pads ? min(carrier_y + cav[1] / 2,  pad_ye - 0.5) : carrier_y + cav[1] / 2;
pcb_holes = [for (sx = [-1, 1]) for (sy = [-1, 1])
    [carrier_x + sx * (pcb_w / 2 - pcb_hole_inset), carrier_y + sy * (pcb_h / 2 - pcb_hole_inset)]];
// Raspberry Pi carrier. Seen from the back you look at the Pi's underside with
// its HDMI edge down, so its SD-card end is on the +x side.
pi_x_sd = nano_x + kippah_fpc_u;               // x of the SD-card end
function pi_at(u, v) = [pi_x_sd - u, pi_y + v];
pi_cav = [pi_x_sd - pi_w - pi_port_out - pi_clear, pi_y - pi_bay,   // x0, y0, x1, y1
          pi_x_sd + pi_clear, pi_y + pi_h + pi_clear];
pi_out = pi_cav + [-carrier_wall, -carrier_wall, carrier_wall, carrier_wall];
pi_face_z = rim_depth + carrier_air + pi_tall; // z of the Pi's top (component) face
pi_height = pi_face_z + pi_t + pi_standoff_h + carrier_roof - rim_depth;
pi_screws = [for (x = [pi_out[0] + 4, pi_out[2] - 4]) for (y = [pi_out[1] - lug_off, pi_out[3] + lug_off]) [x, y]];
// ribbon: up the panel's back, through the plate, then into the connector
// (whose mouth is about 1 mm in from the HDMI edge)
pi_ribbon_need = (pi_y + 1 + panel_h / 2) + (pi_face_z - kippah_fpc_z - (panel_back + foam_gap / 2));
pi_ribbon_slack = ribbon_free - fold_allowance - pi_ribbon_need;

module rounded_rect(x0, y0, x1, y1, r) {
    translate([x0 + r, y0 + r]) offset(r = r) square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]);
}

module box(x0, y0, z0, x1, y1, z1) {
    translate([x0, y0, z0]) cube([x1 - x0, y1 - y0, z1 - z0]);
}

// ------------------------------------------------------------------ frame

module frame() {
    wx = active_w / 2 + window_margin;
    wy = active_h / 2 + window_margin;
    difference() {
        linear_extrude(rim_depth) rounded_rect(outer_x0, outer_y0, outer_x1, outer_y1, corner_r);
        // the panel drops in from the back
        box(pocket_x0, pocket_y0, front_t, pocket_x1, pocket_y1, rim_depth + 1);
        // recess the back cover sits flush in
        translate([0, 0, cover_z]) linear_extrude(back_t + 1)
            rounded_rect(cover_x0 - 0.2, cover_y0 - 0.2, cover_x1 + 0.2, cover_y1 + 0.2, max(0.5, corner_r - rebate_wall));
        // display window, bevelled on the front edge
        translate([active_dx, active_dy, 0]) hull() {
            box(-wx - chamfer, -wy - chamfer, -0.01, wx + chamfer, wy + chamfer, 0.01);
            box(-wx, -wy, chamfer, wx, wy, front_t + 1);
        }
        // screw pilot holes in the corners
        for (p = screws) translate([p[0], p[1], cover_z - pilot_depth]) cylinder(d = pilot_d, h = pilot_depth + 1);
    }
    // shelves the panel's bottom edge rests on, either side of the ribbon
    for (side = [[pocket_x0, ribbon_x - ribbon_w / 2], [ribbon_x + ribbon_w / 2, pocket_x1]])
        box(side[0] - 0.01, pocket_y0 - 0.01, front_t - 0.01, side[1], pocket_y0 + ribbon_room, panel_back);
}

// ------------------------------------------------------------- back cover

// Built in assembly position: the plate fills the frame's recess (inner face
// at z = cover_z) and the pod stands out behind it, around the board.
module back_cover() {
    difference() {
        union() {
            translate([0, 0, cover_z]) linear_extrude(back_t)
                rounded_rect(cover_x0, cover_y0, cover_x1, cover_y1, max(0.5, corner_r - rebate_wall));
            if (back_style == "pod")
                translate([nano_x - pod_out[0] / 2, nano_y - pod_out[1] / 2, cover_z])
                    linear_extrude(pod_top + pod_wall - cover_z) offset(r = 2) offset(delta = -2) square(pod_out);
            if (press_pads) difference() {
                press_pads();
                if (back_style == "pi")         // keep clear of the carrier's screw heads
                    for (p = pi_screws) translate([p[0], p[1], 0]) cylinder(d = head_d + 1, h = 50);
            }
        }
        if (back_style == "pod") {
            // inside of the pod, open towards the panel
            translate([nano_x - pod_in[0] / 2, nano_y - pod_in[1] / 2, cover_z - 1])
                linear_extrude(pod_top - cover_z + 1) offset(r = 1) offset(delta = -1) square(pod_in);
            // opening for the USB plug, at the board's level in the pod wall
            usb();
        } else if (back_style == "pi") {
            px0 = press_pads ? max(pi_cav[0], -pad_xe + 0.5) : pi_cav[0];
            px1 = press_pads ? min(pi_cav[2],  pad_xe - 0.5) : pi_cav[2];
            py0 = press_pads ? max(pi_cav[1], -pad_ye + 0.5) : pi_cav[1];
            py1 = press_pads ? min(pi_cav[3],  pad_ye - 0.5) : pi_cav[3];
            translate([px0, py0, cover_z - 1])
                linear_extrude(back_t + 2) offset(r = 1) offset(delta = -1) square([px1 - px0, py1 - py0]);
            for (p = pi_screws) translate([p[0], p[1], cover_z - 1]) {
                cylinder(d = clear_d, h = back_t + 2);
                translate([0, 0, 1 - 0.01]) cylinder(d1 = head_d, d2 = clear_d, h = head_depth);
            }
        } else {
            // opening under the carrier, for the ribbon and the board's parts
            translate([hole_x0, hole_y0, cover_z - 1])
                linear_extrude(back_t + 2) offset(r = 1) offset(delta = -1) square([hole_x1 - hole_x0, hole_y1 - hole_y0]);
            // the carrier's screws go in from the panel side: countersunk there
            for (p = carrier_screws) translate([p[0], p[1], cover_z - 1]) {
                cylinder(d = clear_d, h = back_t + 2);
                translate([0, 0, 1 - 0.01]) cylinder(d1 = head_d, d2 = clear_d, h = head_depth);
            }
        }
        // countersunk screw holes (head on the outside)
        for (p = screws) translate([p[0], p[1], cover_z - 1]) {
            cylinder(d = clear_d, h = back_t + 2);
            translate([0, 0, 1 + back_t - head_depth]) cylinder(d1 = clear_d, d2 = head_d, h = head_depth + 0.01);
        }
    }
}

// Pads on the cover's inner face over the panel's rim, reaching pad_press past
// its back face, so screwing the cover down clamps the panel against the
// front lip. They stay clear of the ribbon where it folds round the bottom.
module press_pads() {
    z0 = panel_back - pad_press;
    xe = panel_w / 2 - pad_inset - pad_w / 2;          // pad centre lines
    ye = panel_h / 2 - pad_inset - pad_w / 2;
    gap0 = ribbon_x - ribbon_w / 2 - pad_ribbon_gap;
    gap1 = ribbon_x + ribbon_w / 2 + pad_ribbon_gap;
    function spots(half) = let(n = max(2, ceil(2 * half / 45) + 1), a = half - pad_len / 2 - 4)
        [for (i = [0 : n - 1]) -a + 2 * a * i / (n - 1)];
    // top and bottom edges
    for (x = spots(xe), y = [-ye, ye]) {
        x0 = x - pad_len / 2;
        x1 = x + pad_len / 2;
        if (y > 0 || x1 < gap0 || x0 > gap1)
            box(x0, y - pad_w / 2, z0, x1, y + pad_w / 2, cover_z + 0.01);
        else if (y < 0 && x0 < gap0)                     // trim a pad that overlaps the gap
            box(x0, y - pad_w / 2, z0, gap0, y + pad_w / 2, cover_z + 0.01);
        else if (y < 0 && x1 > gap1)
            box(gap1, y - pad_w / 2, z0, x1, y + pad_w / 2, cover_z + 0.01);
    }
    // left and right edges
    for (y = spots(ye - pad_w), x = [-xe, xe])
        box(x - pad_w / 2, y - pad_len / 2, z0, x + pad_w / 2, y + pad_len / 2, cover_z + 0.01);
}

// ---------------------------------------------------------- board carrier

// Built in assembly position: a box open towards the cover plate, standing
// carrier_height off its outside face (z = rim_depth). The protoboard screws
// to standoffs on its roof, parts facing the panel; four screws from the
// panel side of the plate go into its corner lugs.
module carrier() {
    z0 = rim_depth;
    z1 = rim_depth + carrier_height;
    zr = z1 - carrier_roof;                             // inner face of the roof
    difference() {
        union() {
            translate([carrier_x - carrier_out[0] / 2, carrier_y - carrier_out[1] / 2, z0])
                linear_extrude(carrier_height) offset(r = 2) offset(delta = -2) square(carrier_out);
            for (p = carrier_screws) hull() {
                translate([p[0], p[1], z0]) cylinder(d = lug_d, h = carrier_height);
                translate([carrier_x + (p[0] > carrier_x ? 1 : -1) * (carrier_out[0] / 2 - lug_d / 2),
                           carrier_y + (p[1] > carrier_y ? 1 : -1) * (carrier_out[1] / 2 - lug_d / 2), z0])
                    cylinder(d = lug_d, h = carrier_height);
            }
        }
        difference() {
            translate([carrier_x - cav[0] / 2, carrier_y - cav[1] / 2, z0 - 1])
                linear_extrude(zr - z0 + 1) offset(r = 1) offset(delta = -1) square(cav);
            // standoffs, merged into the walls at the corners
            for (p = pcb_holes) translate([p[0], p[1], zr - standoff_h]) cylinder(d = standoff_d, h = standoff_h + 1);
        }
        for (p = pcb_holes) translate([p[0], p[1], zr - standoff_h - 1]) cylinder(d = pilot_d, h = pcb_pilot_depth + 1);
        for (p = carrier_screws) translate([p[0], p[1], z0 - 1]) cylinder(d = pilot_d, h = carrier_pilot_depth + 1);
        // power cable notch at the open edge
        cx = carrier_out[0] / 2;
        cy = carrier_out[1] / 2;
        if (cable_side == "top")
            box(carrier_x - cable_w / 2, carrier_y + cy - carrier_wall - 1, z0 - 1, carrier_x + cable_w / 2, carrier_y + cy + 1, z0 + cable_h);
        if (cable_side == "bottom")
            box(carrier_x - cable_w / 2, carrier_y - cy - 1, z0 - 1, carrier_x + cable_w / 2, carrier_y - cy + carrier_wall + 1, z0 + cable_h);
        if (cable_side == "left")       // +x is the left seen from the front
            box(carrier_x + cx - carrier_wall - 1, carrier_y - cable_w / 2, z0 - 1, carrier_x + cx + 1, carrier_y + cable_w / 2, z0 + cable_h);
        if (cable_side == "right")
            box(carrier_x - cx - 1, carrier_y - cable_w / 2, z0 - 1, carrier_x - cx + carrier_wall + 1, carrier_y + cable_w / 2, z0 + cable_h);
        // vent slots in the roof, between the standoffs
        if (vents) for (i = [-3 : 3])
            translate([carrier_x + i * 9, carrier_y, zr - 1]) linear_extrude(carrier_roof + 2)
                offset(r = 1.5) square([0.01, pcb_h - 30], center = true);
    }
}

// Built in assembly position like carrier(): a box open towards the plate. The
// Pi screws to standoffs on its roof (4 M2.5 self-tapping, before the Kippah
// goes on), component side towards the panel. Openings: the -x end for the
// USB and Ethernet ports, the bottom for the power and touch micro-USB plugs,
// the +x end for the microSD card.
module pi_carrier() {
    z0 = rim_depth;
    z1 = rim_depth + pi_height;
    zr = z1 - carrier_roof;
    zu = pi_face_z + pi_t;                              // the Pi's underside
    difference() {
        union() {
            translate([pi_out[0], pi_out[1], z0]) linear_extrude(pi_height)
                offset(r = 2) offset(delta = -2) square([pi_out[2] - pi_out[0], pi_out[3] - pi_out[1]]);
            for (p = pi_screws) hull() {
                translate([p[0], p[1], z0]) cylinder(d = lug_d, h = pi_height);
                translate([p[0], p[1] > 0 ? pi_out[3] - lug_d / 2 : pi_out[1] + lug_d / 2, z0])
                    cylinder(d = lug_d, h = pi_height);
            }
        }
        difference() {
            translate([pi_cav[0], pi_cav[1], z0 - 1]) linear_extrude(zr - z0 + 1)
                offset(r = 1) offset(delta = -1) square([pi_cav[2] - pi_cav[0], pi_cav[3] - pi_cav[1]]);
            for (h = pi_holes) let(p = pi_at(h[0], h[1]))
                translate([p[0], p[1], zu]) cylinder(d = standoff_d, h = zr - zu + 1);
        }
        for (h = pi_holes) let(p = pi_at(h[0], h[1]))
            translate([p[0], p[1], zu - 1]) cylinder(d = pi_pilot_d, h = pcb_pilot_depth + 1);
        for (p = pi_screws) translate([p[0], p[1], z0 - 1]) cylinder(d = pilot_d, h = carrier_pilot_depth + 1);
        // USB and Ethernet, at the -x end
        box(pi_out[0] - 1, pi_y + 2, z0 - 1, pi_cav[0] + 1, pi_y + pi_h - 2, pi_face_z + 0.5);
        // power and touch micro-USB plugs, through the bottom wall
        for (u = [power_u, kippah_usb_u])
            box(pi_x_sd - u - 7, pi_out[1] - 1, z0 - 1, pi_x_sd - u + 7, pi_cav[1] + 1, pi_face_z + 0.5);
        // microSD card, under the Pi at the +x end
        box(pi_cav[2] - 1, pi_y + pi_h / 2 - 8, pi_face_z - 1, pi_out[2] + 1, pi_y + pi_h / 2 + 8, zr);
        // vent slots in the roof, clear of the standoffs
        if (vents) for (x = [pi_cav[0] + 10 : 9 : pi_cav[2] - 8])
            translate([x, pi_y + pi_h / 2, zr - 1]) linear_extrude(carrier_roof + 2)
                offset(r = 1.5) square([0.01, pi_h - 22], center = true);
    }
}

module usb() {
    z0 = pod_top - usb_h;                     // the board rests against the pod roof side
    hx = pod_out[0] / 2;
    hy = pod_out[1] / 2;
    if (usb_side == "right")  box(nano_x + hx - 4, nano_y - usb_w / 2, z0, nano_x + hx + 1, nano_y + usb_w / 2, pod_top);
    if (usb_side == "left")   box(nano_x - hx - 1, nano_y - usb_w / 2, z0, nano_x - hx + 4, nano_y + usb_w / 2, pod_top);
    if (usb_side == "top")    box(nano_x - usb_w / 2, nano_y + hy - 4, z0, nano_x + usb_w / 2, nano_y + hy + 1, pod_top);
    if (usb_side == "bottom") box(nano_x - usb_w / 2, nano_y - hy - 1, z0, nano_x + usb_w / 2, nano_y - hy + 4, pod_top);
}

// ----------------------------------------------------------------- cradle

gw = rim_depth + 0.6;                         // slot fits the rim
lip = 6;                                      // thickness in front of the frame
up = [sin(tilt), cos(tilt)];                  // up the face of the leaning frame
across = [cos(tilt), -sin(tilt)];             // front-to-back across its bottom edge
F = [lip, 2 + gw * sin(tilt)];                // front-bottom corner of the frame
B = F + gw * across;                          // back-bottom corner, resting lowest

// Side profiles (u = front to back, v = up), extruded across the width. The
// solid pieces are built first and the frame's slot is cut through all of
// them at once (cutting each piece separately leaves a mesh with holes).
module cradle_slot() { polygon([F, B, B + 200 * up, F + 200 * up]); }

module cradle_base() {                        // base, front lip and a low back ledge
    square([B[0] + cradle_depth, 5]);
    square([F[0] + 2, 13]);
    polygon([B + [-1, -B[1]], B + [3, -B[1]], B + 6 * up + [3, 0], B + 6 * up + [-1, 0]]);
}

module cradle_support() {                     // the tall support behind the frame
    polygon([B + [-1, -B[1]], B + [24, -B[1]], B + arm_h * up + [6, 0], B + arm_h * up + [-1, 0]]);
}

// The frame leans back, so a carrier low on its back can reach down into the
// base. Where it would come within 1 mm, the base gets a pocket under it,
// swept up the frame's face so the frame still lifts straight out.
carrier_reach = [carrier_out[0] / 2 + lug_off + lug_d / 2, carrier_out[1] / 2 + lug_off + lug_d / 2];
// x0, y0, x1 of the box with its lugs, and how far it stands off the back
box_span = back_style == "pi"
    ? [pi_out[0], min(pi_out[1], min([for (p = pi_screws) p[1]]) - lug_d / 2), pi_out[2]]
    : [carrier_x - carrier_reach[0], carrier_y - carrier_reach[1], carrier_x + carrier_reach[0]];
box_height = back_style == "pi" ? pi_height : carrier_height;
carrier_low = F[1] + (box_span[1] - outer_y0) * up[1] + (rim_depth + box_height) * across[1];
carrier_pocket = back_style != "pod" && carrier_low < 5 + 1;

module cradle() {
    difference() {
        rotate([90, 0, 90]) cradle_profiles();
        // frame coordinates to the cradle's (frame +x is on the left seen from the front)
        if (carrier_pocket)
            multmatrix([[-1, 0, 0, 0], [0, up[0], across[0], F[0] - outer_y0 * up[0]],
                        [0, up[1], across[1], F[1] - outer_y0 * up[1]], [0, 0, 0, 1]])
                box(box_span[0] - 1, box_span[1] - 1, rim_depth,
                    box_span[2] + 1, outer_y1 + 200, rim_depth + box_height + 1);
    }
}

module cradle_profiles() {
    difference() {
        union() {
            linear_extrude(cradle_w, center = true) cradle_base();
            for (s = [-1, 1]) translate([0, 0, s * (cradle_w - arm_w) / 2])
                linear_extrude(arm_w, center = true) cradle_support();
        }
        linear_extrude(cradle_w + 2, center = true) cradle_slot();
    }
}

// --------------------------------------------------------------- assembly

module panel_dummy() {
    color("#333") translate([-panel_w / 2, -panel_h / 2, front_t]) cube([panel_w, panel_h, panel_t]);
    color("#4a8") translate([active_dx - active_w / 2, active_dy - active_h / 2, front_t - 0.01])
        cube([active_w, active_h, 0.02]);
    if (back_style == "pod")
        color("#2a6") translate([nano_x - nano_w / 2, nano_y - nano_h / 2, pod_top - 6])
            cube([nano_w, nano_h, 1.6]);
}

if (part == "frame") {
    frame();                                                       // front face on the bed
} else if (part == "back") {
    if (press_pads)                                                // outer face on the bed
        rotate([180, 0, 0]) translate([0, 0, -rim_depth]) back_cover();
    else
        translate([0, 0, -cover_z]) back_cover();                  // inner face on the bed
} else if (part == "carrier" && back_style == "pi") {
    rotate([180, 0, 0]) translate([0, 0, -rim_depth - pi_height]) pi_carrier();    // roof on the bed
} else if (part == "carrier") {
    rotate([180, 0, 0]) translate([0, 0, -rim_depth - carrier_height]) carrier();  // roof on the bed
} else if (part == "cradle") {
    cradle();
} else {
    color("#c9a26b") frame();
    panel_dummy();
    color("#8b5a2b", 0.85) translate([0, 0, 20]) back_cover();     // pulled back to show inside
    if (back_style == "pi") {
        color("#6b4a2b", 0.85) translate([0, 0, 40]) pi_carrier();
        translate([0, 0, 40]) pi_dummy();
    }
    if (back_style == "carrier") {
        color("#6b4a2b", 0.85) translate([0, 0, 40]) carrier();
        color("#2a6") translate([carrier_x - pcb_w / 2, carrier_y - pcb_h / 2,
                                 40 + rim_depth + cav_depth - standoff_h - 1.6]) cube([pcb_w, pcb_h, 1.6]);
    }
}

if (back_style == "carrier")
    echo(str("carrier stands ", carrier_height, " mm off the back, ", carrier_out[0] + 2 * lug_off + lug_d, " x ",
             carrier_out[1] + 2 * lug_off + lug_d, " mm with lugs; ribbon tail ",
             carrier_x + pcb_w / 2 - nano_x - tail_w / 2, "-", carrier_x + pcb_w / 2 - nano_x + tail_w / 2,
             " mm from the board's right edge seen from the back; cradle arms start ",
             cradle_w / 2 - arm_w, " mm either side of centre, carrier reaches ",
             max([for (p = carrier_screws) abs(p[0])]) + lug_d / 2,
             carrier_pocket ? str("; pocket in the cradle's base, ", 5 - carrier_low + 1, " mm deep") : ""));

// rough Pi 3 B + Kippah, for the assembly view
module pi_dummy() {
    color("#2a6") translate([pi_x_sd - pi_w, pi_y, pi_face_z]) cube([pi_w, pi_h, pi_t]);
    color("#ccc") translate([pi_x_sd - pi_w - pi_port_out, pi_y + 2, pi_face_z - pi_tall]) cube([21, 52, pi_tall]);
    color("#24a") translate([pi_x_sd - 65, pi_y, pi_face_z - 12.6]) cube([65, 56.5, 1.6]);
    color("#222") translate([pi_x_sd - kippah_fpc_u - 12, pi_y + 0.5, pi_face_z - kippah_fpc_z - 1])
        cube([24, 5, 2]);
}

if (back_style == "pi")
    echo(str("Pi carrier stands ", pi_height, " mm off the back, x ", pi_out[0], " to ", pi_out[2],
             ", y ", pi_out[1], " to ", pi_out[3], "; ribbon needs ", pi_ribbon_need, " of ",
             ribbon_free - fold_allowance, " mm (slack ", pi_ribbon_slack, ")",
             "; cradle arms start ", cradle_w / 2 - arm_w, " mm either side of centre",
             carrier_pocket ? str("; pocket in the cradle's base, ", 5 - carrier_low + 1, " mm deep") : ""));

if (back_style == "pod")
echo(str("rim thickness ", rim_depth, " mm; pod stands ", pod_height, " mm off the back; ",
          "board centre ", nano_y + panel_h / 2, " mm above the panel's bottom edge; seen from the front: ",
          "board centre ", nano_x + panel_w / 2, " mm from the left edge, ribbon gap ",
          ribbon_x - ribbon_w / 2 + panel_w / 2, "-", ribbon_x + ribbon_w / 2 + panel_w / 2, " mm from the left edge"));
